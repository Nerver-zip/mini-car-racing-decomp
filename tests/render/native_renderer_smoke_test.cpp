#include "mcr/render/native_gl_config.hpp"
#include "mcr/render/native_renderer.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <vector>

namespace {

struct NativeWindowIdentity {
    SDL_WindowID id{};
    Sint64 x11_window{};
    void *wayland_surface{};
    void *wayland_toplevel{};
};

NativeWindowIdentity native_window_identity(SDL_Window *window) {
    const auto properties = SDL_GetWindowProperties(window);
    return {SDL_GetWindowID(window),
            SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0),
            SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr),
            SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_XDG_TOPLEVEL_POINTER, nullptr)};
}

void print_native_window_identity(const char *phase, SDL_Window *window) {
    const auto identity = native_window_identity(window);
    std::cout << phase << " sdl_window=" << identity.id
              << " native_window=" << identity.x11_window
              << " wayland_surface=" << identity.wayland_surface
              << " wayland_toplevel=" << identity.wayland_toplevel << '\n';
}

bool same_native_window(const NativeWindowIdentity &before,
                        const NativeWindowIdentity &after) {
    if (before.id == 0 || before.id != after.id) return false;
    if (before.x11_window != 0 || after.x11_window != 0)
        return before.x11_window != 0 && before.x11_window == after.x11_window;
    if (before.wayland_surface || after.wayland_surface)
        return before.wayland_surface && before.wayland_surface == after.wayland_surface &&
               before.wayland_toplevel == after.wayland_toplevel;
    // SDL's platform handle is unavailable on this backend. The SDL object
    // check below still exercises the handoff, though OS identity is unverified.
    return true;
}

// Renderer setup happens before display. Its subsequent race handoff must not
// replace the native window, and the same frontend renderer must work on return.
bool frontend_race_reuses_window() {
    if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    if (!mcr::render::configure_native_gl()) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return false;
    }
    SDL_Window* window = SDL_CreateWindow("MCR transition", 640, 480,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
                                              SDL_WINDOW_RESIZABLE);
    if (!window) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return false;
    }
    const auto before_renderer = native_window_identity(window);
    SDL_Renderer* frontend = SDL_CreateRenderer(window, nullptr);
    bool ok = frontend != nullptr;
    if (!frontend) {
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return false;
    }
    ok = SDL_SetRenderLogicalPresentation(frontend, 640, 480,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX) && ok;
    const auto identity = native_window_identity(window);
    const char *backend = identity.x11_window != 0 ? "X11"
                          : identity.wayland_surface ? "Wayland"
                                                    : "SDL handle unavailable";
    std::cout << "transition backend=" << backend << " sdl_window=" << identity.id
              << " native_window=" << identity.x11_window
              << " wayland_surface=" << identity.wayland_surface << '\n';
    print_native_window_identity("after initial renderer", window);
    ok = ok && (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0 &&
         before_renderer.id == identity.id;
    if (!SDL_ShowWindow(window)) ok = false;
    const auto shown_identity = native_window_identity(window);
    if (ok) {
        mcr::render::NativeRendererConfig config;
        config.window = window;
        {
            mcr::render::NativeRenderer race(config);
            print_native_window_identity("during race context", race.window());
            ok = race.window() == window &&
                 same_native_window(shown_identity, native_window_identity(race.window()));
            race.present();
        }
        ok = ok && SDL_GetWindowFromID(identity.id) == window &&
             same_native_window(shown_identity, native_window_identity(window));
        print_native_window_identity("after race context", window);
        if (!SDL_SetWindowSize(window, 780, 500) || !SDL_SyncWindow(window)) ok = false;
        SDL_Event mouse{};
        mouse.type = SDL_EVENT_MOUSE_MOTION;
        mouse.motion.windowID = SDL_GetWindowID(window);
        mouse.motion.x = 390.0F;
        mouse.motion.y = 250.0F;
        if (!SDL_ConvertEventToRenderCoordinates(frontend, &mouse)) ok = false;
        ok = ok && std::abs(mouse.motion.x - 320.0F) < 0.01F &&
             std::abs(mouse.motion.y - 240.0F) < 0.01F;
        if (!SDL_SetRenderDrawColor(frontend, 0, 0, 0, 255) ||
            !SDL_RenderClear(frontend) || !SDL_RenderPresent(frontend)) ok = false;
        ok = ok && same_native_window(shown_identity, native_window_identity(window));
        print_native_window_identity("after frontend presentation", window);
    }
    SDL_DestroyRenderer(frontend);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return ok;
}

// A window manager can make the race window larger than the 640x480 picture:
// the overlay must stay centred, with the rest cleared.
bool letterbox_follows_window_size() {
    // On Wayland a hidden EGL window can report the requested size while
    // still drawing into its initial buffer. Map it before the resize.
    mcr::render::NativeRenderer renderer({"MCR renderer letterbox", 640, 480});
    renderer.present();
    if (!SDL_SyncWindow(renderer.window())) return false;
    if (!SDL_SetWindowSize(renderer.window(), 780, 500) ||
        !SDL_SyncWindow(renderer.window())) {
        return false;
    }
    // The GL drawable takes the new size at the next swap.
    renderer.present();
    const std::vector<std::uint8_t> picture(640U * 480U * 4U, 255U);
    renderer.begin_letterboxed_frame(640U, 480U);
    renderer.draw_screen_overlay_rgba(640U, 480U, picture);
    int width = 0;
    int height = 0;
    const auto pixels = renderer.read_rgba(width, height);
    const auto red = [&](int x, int y) {
        return pixels[(static_cast<std::size_t>(y) * width + x) * 4U];
    };
    // 640x480 scaled into 780x500 is 667x500 at x 56.
    return width == 780 && height == 500 && red(20, 250) == 0U &&
           red(760, 250) == 0U && red(60, 5) == 255U && red(718, 495) == 255U &&
           red(390, 250) == 255U;
}

// The same race picture under each policy, at exact pixels. A denser internal
// target must not move it.
bool output_policies_place_the_picture() {
    using namespace mcr::render;
    struct Case {
        OutputPolicy output;
        Extent internal;
        Viewport expected;
    };
    const std::array cases{
        Case{{ScalePolicy::fit, Sampling::nearest}, {}, {12, 0, 776, 582}},
        Case{{ScalePolicy::integer, Sampling::nearest}, {}, {80, 51, 640, 480}},
        Case{{ScalePolicy::fit, Sampling::linear}, {1280, 960}, {12, 0, 776, 582}},
    };
    // Left half red, right half green, and a blue HUD mark in one corner.
    std::vector<std::uint16_t> background(640U * 480U);
    for (std::size_t i = 0; i < background.size(); ++i)
        background[i] = i % 640U < 320U ? 0xf800U : 0x07e0U;
    std::vector<std::uint16_t> hud(640U * 480U);
    for (std::size_t y = 464U; y < 480U; ++y)
        for (std::size_t x = 624U; x < 640U; ++x) hud[y * 640U + x] = 0x001fU;
    for (const auto &c : cases) {
        NativeRendererConfig config{"MCR output policy", 800, 582};
        config.output = c.output;
        config.internal = c.internal;
        NativeRenderer renderer(config);
        renderer.present();
        (void)SDL_SyncWindow(renderer.window());
        renderer.replace_background_rgb565(640U, 480U, background);
        renderer.begin_letterboxed_frame(640U, 480U);
        renderer.draw_screen_overlay_rgb565(640U, 480U, background);
        renderer.draw_screen_overlay_rgb565(640U, 480U, hud);
        int width = 0, height = 0;
        const auto pixels = renderer.read_rgba(width, height);
        if (width != 800 || height != 582) return false;
        const auto shown = renderer.presentation();
        const auto is = [&](int x, int y, std::array<std::uint8_t, 3> rgb) {
            const auto at = (static_cast<std::size_t>(y) * width + x) * 4U;
            return std::abs(pixels[at] - rgb[0]) < 9 && std::abs(pixels[at + 1U] - rgb[1]) < 9 &&
                   std::abs(pixels[at + 2U] - rgb[2]) < 9;
        };
        const auto v = c.expected;
        const bool exact =
            shown.output == v && shown.logical == Extent{640, 480} &&
            is(v.x - 1, 300, {0, 0, 0}) && is(v.x + v.width, 300, {0, 0, 0}) &&
            is(v.x, v.y, {255, 0, 0}) && is(v.x + v.width / 2 - 3, 300, {255, 0, 0}) &&
            is(v.x + v.width / 2 + 3, 300, {0, 255, 0}) &&
            is(v.x + v.width - 1, v.y + v.height - 1, {0, 0, 255}) &&
            is(v.x + v.width - 1, v.y + v.height - 22, {0, 255, 0});
        int picture_width = 0, picture_height = 0;
        (void)renderer.read_picture_rgba(picture_width, picture_height);
        const auto internal = c.internal.empty() ? Extent{640, 480} : c.internal;
        if (!exact || Extent{picture_width, picture_height} != internal) {
            std::cerr << "picture at " << shown.output.x << ',' << shown.output.y << ' '
                      << shown.output.width << 'x' << shown.output.height << " internal "
                      << picture_width << 'x' << picture_height << '\n';
            return false;
        }
    }
    return true;
}

}  // namespace

int main() {
    try {
        if (!frontend_race_reuses_window()) {
            std::cerr << "frontend/race window transition failed\n";
            return 1;
        }
        if (!output_policies_place_the_picture()) {
            std::cerr << "output policy placed the race picture wrongly\n";
            return 1;
        }
        if (!letterbox_follows_window_size()) {
            std::cerr << "overlay did not follow a resized window\n";
            return 1;
        }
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

        const std::array<std::uint16_t, 2U> background_rgb565{0x528aU, 0x001fU};
        renderer.replace_background_rgb565(2U, 1U, background_rgb565);
        frame.show_texture_atlas = false;
        renderer.draw(camera, frame);
        const auto composed_pixels = renderer.read_rgba(width, height);
        const auto pixel_at = [&composed_pixels, width](int x, int y) {
            const auto offset = (static_cast<std::size_t>(y) *
                static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
            return std::array<std::uint8_t, 3U>{
                composed_pixels[offset], composed_pixels[offset + 1U],
                composed_pixels[offset + 2U]};
        };
        if (pixel_at(20, 50) != std::array<std::uint8_t, 3U>{82U, 81U, 82U} ||
            pixel_at(300, 50) != std::array<std::uint8_t, 3U>{0U, 0U, 255U} ||
            pixel_at(20, 10) == std::array<std::uint8_t, 3U>{255U, 0U, 0U} ||
            pixel_at(20, 10) == std::array<std::uint8_t, 3U>{0U, 0U, 255U}) {
            const auto left = pixel_at(20, 50);
            const auto right = pixel_at(300, 50);
            const auto margin = pixel_at(20, 10);
            std::cerr << "RGB565 course background was not composed with centered aspect ratio: "
                      << static_cast<int>(left[0]) << ',' << static_cast<int>(left[1]) << ','
                      << static_cast<int>(left[2]) << " / " << static_cast<int>(right[0]) << ','
                      << static_cast<int>(right[1]) << ',' << static_cast<int>(right[2]) << " / "
                      << static_cast<int>(margin[0]) << ',' << static_cast<int>(margin[1]) << ','
                      << static_cast<int>(margin[2]) << '\n';
            return 1;
        }
        frame.native_scanline_preview = true;
        renderer.draw(camera, frame);
        const auto composed_scanline = renderer.read_rgba(width, height);
        const auto scanline_pixel_at = [&composed_scanline, width](int x, int y) {
            const auto offset = (static_cast<std::size_t>(y) *
                static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
            return std::array<std::uint8_t, 3U>{
                composed_scanline[offset], composed_scanline[offset + 1U],
                composed_scanline[offset + 2U]};
        };
        if (renderer.read_geometry_coverage_pixels(frame.width, frame.height) < 100U ||
            scanline_pixel_at(20, 50) != std::array<std::uint8_t, 3U>{82U, 81U, 82U} ||
            scanline_pixel_at(300, 50) != std::array<std::uint8_t, 3U>{0U, 0U, 255U}) {
            std::cerr << "scanline vehicle did not preserve the RGB565 underlay\n";
            return 1;
        }
        frame.native_scanline_preview = false;
        renderer.clear_background();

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

        // Exercise the main-view mode-1 horizontal two-sample compositor with
        // an explicit projected fixture. This is a backend smoke, not a claim
        // that the synthetic coordinates match the original game.
        mcr::render::NativePickerProjection race_projection;
        race_projection.vertices = {
            {0, 30 * 65'536, 0}, {40 * 65'536, 30 * 65'536, 0},
            {20 * 65'536, 30 * 65'536, 30},
        };
        race_projection.bounds = {20, 20, 80, 30};
        std::vector<std::uint16_t> race_background(640U * 460U, 0x07e0U);
        renderer.replace_background_rgb565(640U, 460U, race_background);
        renderer.replace_race_projection(race_projection, true);
        // Exercise a 640x460 source raster fitted into a wider viewport. The
        // mode-1 CPU surface stride must use its source width, not the display
        // viewport width.
        frame.width = 1280;
        frame.height = 800;
        frame.race_projection_preview = true;
        renderer.draw(camera, frame);
        if (!renderer.native_viewport_clipping_succeeded() ||
            renderer.read_geometry_coverage_pixels(frame.width, frame.height) < 100U) {
            std::cerr << "mode-1 projected scanline path produced insufficient geometry\n";
            return 1;
        }

        // The race path uses native-style average-depth painter ordering. Put
        // the farther red face first in the source array and the nearer green
        // face second. Sorting low-to-high depth must draw red last. This is a
        // deterministic synthetic check; it does not claim native tie parity.
        mcr::render::VehicleMesh painter_mesh;
        painter_mesh.source_vertices = {
            {0, 0, 200}, {80, 0, 200}, {0, 40, 200},
            {0, 0, 100}, {80, 0, 100}, {0, 40, 100},
        };
        painter_mesh.display_minimum = {-1.0, -1.0, -1.0};
        painter_mesh.display_maximum = {1.0, 1.0, 1.0};
        mcr::render::VehicleFace farther_red;
        farther_red.vertex_indices = {0U, 1U, 2U, 2U};
        farther_red.raw_color_components = {255U, 0U, 0U};
        farther_red.corner_count = 3U;
        farther_red.texture_selector = 0xffU;
        mcr::render::VehicleFace nearer_green;
        nearer_green.vertex_indices = {3U, 4U, 5U, 5U};
        nearer_green.raw_color_components = {0U, 255U, 0U};
        nearer_green.corner_count = 3U;
        nearer_green.texture_selector = 0xffU;
        painter_mesh.faces = {farther_red, nearer_green};
        renderer.clear_background();
        renderer.replace_scene(painter_mesh, {});
        mcr::render::NativePickerProjection painter_projection;
        painter_projection.vertices = {
            {0, 200 * 65'536, 0}, {80 * 65'536, 200 * 65'536, 0},
            {0, 200 * 65'536, 40},
            {0, 100 * 65'536, 0}, {80 * 65'536, 100 * 65'536, 0},
            {0, 100 * 65'536, 40},
        };
        painter_projection.bounds = {50, 50, 80, 40};
        renderer.replace_race_projection(painter_projection, true);
        frame.width = 320;
        frame.height = 240;
        frame.backface_culling = false;
        renderer.draw(camera, frame);
        const auto painter_pixels = renderer.read_rgba(width, height);
        const auto painter_sample_offset =
            (static_cast<std::size_t>(60) * static_cast<std::size_t>(width) +
             static_cast<std::size_t>(60)) * 4U;
        const std::array<std::uint8_t, 3U> painter_sample{
            painter_pixels[painter_sample_offset],
            painter_pixels[painter_sample_offset + 1U],
            painter_pixels[painter_sample_offset + 2U],
        };
        if (painter_sample[0] < 150U || painter_sample[1] > 40U ||
            painter_sample[2] > 40U) {
            std::cerr << "race painter ordering did not draw the higher average-Z face last: "
                      << static_cast<int>(painter_sample[0]) << ','
                      << static_cast<int>(painter_sample[1]) << ','
                      << static_cast<int>(painter_sample[2])
                      << " coverage=" << renderer.read_geometry_coverage_pixels(
                             frame.width, frame.height)
                      << " drawable=" << width << 'x' << height << '\n';
            return 1;
        }
        frame.race_projection_preview = false;
        renderer.clear_race_projection();
        renderer.clear_background();
        frame.width = 320;
        frame.height = 240;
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

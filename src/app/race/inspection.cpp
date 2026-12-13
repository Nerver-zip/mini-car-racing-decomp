#include "viewer.hpp"

#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/render/catalog_selection.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace mcr::app::race {

// Diagnostic inspection has its own controls and orbit camera. It never
// advances the driving simulation.
int Viewer::inspect() {
    std::cout << "controls=0-7:model Left/Right:variant comma/period:course "
                 "P:A1-matrix-projection/diagnostic-orbit left-drag:diagnostic-orbit "
                 "C:projected-winding-cull-mode mouse-wheel:diagnostic-zoom "
                 "R:reset-A1-reference Esc:quit\n"
              << (frame.race_projection_preview &&
                          course.resource_id == canonical_course_resource &&
                          vehicle.model == canonical_vehicle_model &&
                          vehicle.variant == canonical_vehicle_variant
                      ? "fidelity=A1 zero-angle body+wheel vertices replayed;"
                        " face preparation, lighting, pose, HUD and full-frame parity unverified\n"
                  : frame.race_projection_preview
                      ? "fidelity=captured A1 matrix is diagnostic for this DAT selection;"
                        " original pose, Z baseline and face parity are unverified\n"
                      : "fidelity=background-only exact captures; projected mode unavailable or "
                        "toggled off\n");
    if (options.capture_path) {
        renderer.draw(camera, frame);
        renderer.present();
        int capture_width{};
        int capture_height{};
        const auto pixels = renderer.read_rgba(capture_width, capture_height);
        write_ppm(*options.capture_path, capture_width, capture_height, pixels);
        std::cout << "capture=" << options.capture_path->string() << " size=" << capture_width
                  << 'x' << capture_height << '\n';
        return 0;
    }

    bool running = true;
    bool needs_redraw = true;
    bool orbit_dragging = false;
    float previous_mouse_x{};
    float previous_mouse_y{};
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            // This is a static scene: recompute and upload only after input or
            // a window event, rather than rebuilding the raster every frame.
            needs_redraw = true;
            if (event.type == SDL_EVENT_QUIT)
                running = false;
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                     event.button.button == SDL_BUTTON_LEFT) {
                orbit_dragging = true;
                previous_mouse_x = event.button.x;
                previous_mouse_y = event.button.y;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_LEFT) {
                orbit_dragging = false;
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && orbit_dragging) {
                camera.orbit(event.motion.x - previous_mouse_x, event.motion.y - previous_mouse_y);
                previous_mouse_x = event.motion.x;
                previous_mouse_y = event.motion.y;
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                camera.zoom(static_cast<float>(event.wheel.y));
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const auto key = event.key.key;
                bool reload_vehicle = false;
                if (key == SDLK_ESCAPE)
                    running = false;
                else if (key == SDLK_P) {
                    use_a1_matrix_projection = !use_a1_matrix_projection;
                } else if (key == SDLK_C) {
                    projected_culling_mode = (projected_culling_mode + 1) % 3;
                    frame.backface_culling = projected_culling_mode != 0;
                    frame.reverse_scanline_winding = projected_culling_mode == 2;
                    std::cout << "projected_culling_mode="
                              << (projected_culling_mode == 0   ? "off"
                                  : projected_culling_mode == 1 ? "normal"
                                                                : "reversed")
                              << '\n';
                } else if (key >= SDLK_0 && key <= SDLK_7) {
                    reload_vehicle =
                        scene.select_vehicle_model(static_cast<std::size_t>(key - SDLK_0));
                } else if (key == SDLK_LEFT || key == SDLK_RIGHT) {
                    scene.vehicle.cycle_variant(key == SDLK_RIGHT ? 1 : -1);
                    reload_vehicle = true;
                } else if (key == SDLK_COMMA || key == SDLK_PERIOD) {
                    const auto next = app::adjacent_confirmed_liga_course_resource(
                        course.resource_id, key == SDLK_PERIOD);
                    if (next && scene.select_course(*next))
                        replace_course(*next);
                    else
                        std::cerr
                            << "course selection is bounded to confirmed Liga A-G resources 0-34\n";
                } else if (key == SDLK_R) {
                    scene.reset_to_canonical_a1();
                    replace_course(scene.course_resource_id);
                    replace_vehicle();
                    camera.fit(vehicle.mesh.display_minimum, vehicle.mesh.display_maximum);
                    use_a1_matrix_projection = true;
                    projected_culling_mode = 1;
                }
                if (reload_vehicle) replace_vehicle();
                frame.race_projection_preview =
                    use_a1_matrix_projection && active_race_projection.has_value();
                frame.backface_culling =
                    frame.race_projection_preview && projected_culling_mode != 0;
                frame.reverse_scanline_winding =
                    frame.race_projection_preview && projected_culling_mode == 2;
                if (key == SDLK_P && !active_race_projection) {
                    std::cout << "a1_matrix_projection=unavailable for current vehicle;"
                                 " using diagnostic orbit\n";
                }
                if (reload_vehicle || key == SDLK_COMMA || key == SDLK_PERIOD || key == SDLK_R ||
                    key == SDLK_P) {
                    report_state(course, vehicle, renderer.graphics_description(),
                                 frame.race_projection_preview,
                                 active_race_projection ? &*active_race_projection : nullptr,
                                 projected_culling_mode);
                }
            }
        }
        fit_frame_to_window();
        frame.race_projection_preview =
            use_a1_matrix_projection && active_race_projection.has_value();
        frame.backface_culling = frame.race_projection_preview && projected_culling_mode != 0;
        frame.reverse_scanline_winding =
            frame.race_projection_preview && projected_culling_mode == 2;
        if (running && needs_redraw) {
            renderer.draw(camera, frame);
            renderer.present();
            needs_redraw = false;
        }
        SDL_Delay(16);
    }
    return 0;
}

} // namespace mcr::app::race

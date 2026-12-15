#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_drive_scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr int frame_width = 640;
constexpr int frame_height = 460;
constexpr std::uint16_t background_rgb565 = 0xffffU;

void write_ppm(const std::filesystem::path& path,
               const std::vector<std::uint8_t>& pixels) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    if (!output) throw std::runtime_error("could not create PPM capture");
    output << "P6\n" << frame_width << ' ' << frame_height << "\n255\n";
    for (std::size_t pixel = 0U;
         pixel < static_cast<std::size_t>(frame_width) * frame_height; ++pixel) {
        const auto offset = pixel * 4U;
        output.put(static_cast<char>(pixels[offset]));
        output.put(static_cast<char>(pixels[offset + 1U]));
        output.put(static_cast<char>(pixels[offset + 2U]));
    }
    if (!output) throw std::runtime_error("could not write PPM capture");
}

[[nodiscard]] mcr::render::VehicleMesh make_mesh(bool include_body) {
    mcr::render::VehicleMesh mesh;
    mesh.source_vertices = {{-30, -25, 0}, {30, -25, 0}, {0, 35, 0}};
    mesh.source_bounds = {{-30, -25, 0}, {30, 35, 0}};
    mesh.display_center = {0.0, 0.0, 0.0};
    mesh.display_scale = 1.0;
    mesh.display_minimum = {-1.0, -1.0, -1.0};
    mesh.display_maximum = {1.0, 1.0, 1.0};
    if (include_body) {
        mesh.triangle_count = 1U;
        mesh.triangle_indices = {0U, 1U, 2U};
        mcr::render::VehicleFace face;
        face.vertex_indices = {0U, 1U, 2U, 2U};
        face.raw_color_components = {255U, 24U, 8U};
        face.corner_count = 3U;
        face.texture_selector = 0xffU;
        mesh.faces.push_back(face);
    }
    return mesh;
}

[[nodiscard]] mcr::render::NativePickerProjection make_projection(
    double heading, int center_x, int center_y) {
    constexpr std::array<std::array<int, 2U>, 3U> local_vertices{{
        {{-30, -25}}, {{30, -25}}, {{0, 35}},
    }};
    const auto cosine = std::cos(heading);
    const auto sine = std::sin(heading);
    mcr::render::NativePickerProjection projection;
    projection.bounds = {0, 0, frame_width, frame_height};
    projection.vertices.reserve(local_vertices.size());
    for (const auto& vertex : local_vertices) {
        const auto x = center_x + static_cast<int>(std::lround(
            static_cast<double>(vertex[0]) * cosine -
            static_cast<double>(vertex[1]) * sine));
        const auto y = center_y + static_cast<int>(std::lround(
            static_cast<double>(vertex[0]) * sine +
            static_cast<double>(vertex[1]) * cosine));
        // The mode-1 body projector stores X in the horizontal 2x
        // intermediate-buffer coordinate system.
        projection.vertices.push_back(
            {x * 131'072, 0, static_cast<std::int16_t>(y)});
    }
    return projection;
}

[[nodiscard]] std::vector<std::uint8_t> capture_frame(
    mcr::render::NativeRenderer& renderer,
    const mcr::render::NativePickerProjection& projection,
    const mcr::render::NativeVisibilityRuns* shadow_runs,
    const std::vector<mcr::render::NativeProjectedVertex>& shadow_polygon,
    mcr::render::NativeRaceHud hud = {}) {
    renderer.replace_race_projection(projection, true);
    if (shadow_runs != nullptr) {
        renderer.replace_race_ground_shadow({shadow_polygon, *shadow_runs, 0, 1U, std::nullopt});
    } else {
        renderer.clear_race_ground_shadow();
    }
    mcr::render::NativeFrameOptions frame;
    frame.race_hud = std::move(hud);
    frame.width = frame_width;
    frame.height = frame_height;
    frame.show_texture_atlas = false;
    frame.show_native_wheels = false;
    frame.race_projection_preview = true;
    renderer.draw(mcr::render::OrbitCamera{}, frame);
    int width = 0;
    int height = 0;
    auto pixels = renderer.read_rgba(width, height);
    if (width != frame_width || height != frame_height ||
        pixels.size() != static_cast<std::size_t>(frame_width) *
                             static_cast<std::size_t>(frame_height) * 4U) {
        throw std::runtime_error("renderer returned an unexpected frame size");
    }
    return pixels;
}

[[nodiscard]] mcr::render::NativeVisibilityRuns make_shadow_runs() {
    mcr::render::NativeVisibilityRuns runs;
    runs.left_x = 0;
    runs.right_x = frame_width;
    runs.rows.resize(static_cast<std::size_t>(frame_height));
    for (auto& row : runs.rows) {
        row.push_back({0, static_cast<std::int16_t>(frame_width), 0U});
    }
    return runs;
}

[[nodiscard]] bool run_vehicle_visibility_shadow_regression() {
    try {
        mcr::render::NativeRenderer renderer(
            {"MCR vehicle visibility shadow", frame_width, frame_height, true});
        renderer.replace_scene(make_mesh(true), {});
        renderer.replace_background_rgb565(
            frame_width, frame_height,
            std::vector<std::uint16_t>(frame_width * frame_height, 0xffffU));
        auto projection = make_projection(0.0, 130, 130);
        auto runs = make_shadow_runs();
        const auto render_with_split = [&](std::uint16_t left_code,
                                           std::uint16_t right_code) {
            for (auto& row : runs.rows) {
                row = {{0, 130, left_code}, {130, frame_width, right_code}};
            }
            renderer.replace_race_visibility(runs, 0, 0x6U);
            return capture_frame(renderer, projection, nullptr, {});
        };
        const auto clear = render_with_split(0U, 0U);
        const auto left = render_with_split(1U, 0U);
        const auto right = render_with_split(0U, 1U);
        const auto restored = render_with_split(0U, 0U);
        const auto channel = [](const auto& pixels, int x, int y) {
            return pixels[(static_cast<std::size_t>(y) * frame_width +
                           static_cast<std::size_t>(x)) * 4U];
        };
        // Both pixels are inside the same flat body face. A spatial flag
        // crossing must darken just its side and disappear on the next frame.
        if (clear != restored ||
            channel(left, 120, 120) >= channel(clear, 120, 120) ||
            channel(left, 140, 120) != channel(clear, 140, 120) ||
            channel(right, 140, 120) >= channel(clear, 140, 120) ||
            channel(right, 120, 120) != channel(clear, 120, 120)) {
            std::cerr << "vehicle visibility shading did not follow the run boundary\n";
            return false;
        }
        projection.native_face_light_levels = {5U};
        const auto low_light = capture_frame(renderer, projection, nullptr, {});
        projection.native_face_light_levels = {31U};
        const auto high_light = capture_frame(renderer, projection, nullptr, {});
        if (channel(low_light, 120, 120) >= channel(high_light, 120, 120) ||
            channel(low_light, 140, 120) >= channel(high_light, 140, 120)) {
            std::cerr << "projected face light levels did not affect body color\n";
            return false;
        }
        return true;
    } catch (const std::exception& error) {
        std::cerr << "vehicle visibility shadow regression failed: "
                  << error.what() << '\n';
        return false;
    }
}

[[nodiscard]] bool run_independent_target_material_regression() {
    try {
        mcr::render::NativeRenderer renderer(
            {"MCR independent target material", frame_width, frame_height, true});
        auto owner = make_mesh(true);
        auto target = owner;
        target.faces[0].raw_color_components = {8U, 24U, 255U};
        renderer.replace_scene(owner, {});
        renderer.replace_race_ghost_scene(target, {});
        renderer.replace_background_rgb565(frame_width, frame_height,
            std::vector<std::uint16_t>(frame_width * frame_height, background_rgb565));
        mcr::render::NativeRaceGhost ghost;
        ghost.projection = make_projection(0.0, 300, 130);
        ghost.opaque = true;
        renderer.replace_race_ghost(ghost);
        const auto image = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        const auto at = [&](int x, int channel) {
            return image[(static_cast<std::size_t>(130) * frame_width + x) * 4U + channel];
        };
        if (at(130, 0) <= at(130, 2) || at(300, 2) <= at(300, 0)) {
            std::cerr << "controlled target did not use its independent material\n";
            return false;
        }
        // Replacing the owner scene clears the optional target scene.
        renderer.replace_scene(owner, {});
        renderer.replace_race_ghost(ghost);
        const auto fallback = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        const auto pixel = (static_cast<std::size_t>(130) * frame_width + 300U) * 4U;
        if (fallback[pixel] <= fallback[pixel + 2U]) {
            std::cerr << "target material was not cleared on scene replacement\n";
            return false;
        }
        const mcr::render::DiagnosticMaterial target_material{};
        const std::array opponent_scenes{
            mcr::render::NativeRaceOpponentScene{&target, &target_material},
            mcr::render::NativeRaceOpponentScene{&owner, &target_material}};
        renderer.replace_race_opponent_scenes(opponent_scenes);
        mcr::render::NativeRaceOpponent opponent;
        opponent.scene_index = 0U;
        opponent.projection = make_projection(0.0, 130, 130);
        renderer.replace_race_opponents({opponent});
        const auto behind = capture_frame(renderer,
            make_projection(0.0, 130, 130), nullptr, {});
        const auto overlap = (static_cast<std::size_t>(130) * frame_width + 130U) * 4U;
        if (behind[overlap] <= behind[overlap + 2U]) {
            std::cerr << "opponent behind the player was not occluded by the player\n";
            return false;
        }
        opponent.over_player = true;
        renderer.replace_race_opponents({opponent});
        const auto ahead = capture_frame(renderer,
            make_projection(0.0, 130, 130), nullptr, {});
        if (ahead[overlap + 2U] <= ahead[overlap]) {
            std::cerr << "opponent ahead of the player did not draw over the player\n";
            return false;
        }
        // Submit the nearer blue car first. A green sprite in between the
        // two cars must disappear behind blue, then reappear at greater depth.
        opponent.scene_depth = 30;
        auto distant = opponent;
        distant.scene_depth = -10;
        distant.scene_index = 1;
        renderer.replace_race_opponents({opponent, distant});
        // The same subtype-3 segment must blend with the nearer body only
        // when its projected depth places it in front of that body.
        mcr::render::OriginalTracerLine line{};
        line.p1_x = 125;
        line.p2_x = 135;
        line.p1_y = line.p2_y = 130;
        line.mask_r = 0xf800;
        line.mask_g = 0x07e0;
        line.mask_b = 0x001f;
        line = mcr::render::make_original_tracer_format(line, 0xfff080, 5, 11, 6, 5, 5, 0);
        const auto overlap_color = [&] {
            std::uint16_t sample{};
            (void)capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {},
                [&](const auto &pixels, std::size_t) { sample = pixels[130 * frame_width + 130]; });
            return sample;
        };
        // The prepared material has nonzero red and green, and the rasterizer
        // also applies face lighting. Use the actual unoccluded RGB565 pixel.
        const auto blue = overlap_color();
        const auto blended_line =
            mcr::render::blend_original_tracer_pixel(blue, line, 5 + 6 * (500 / 11));
        if (blue == blended_line) return false;
        for (int depth : {20, 40}) {
            renderer.replace_race_tracers({{line, true, depth}});
            if (overlap_color() != (depth == 20 ? blue : blended_line)) {
                std::cerr << "Tracer composited on the wrong side of the opponent\n";
                return false;
            }
        }
        renderer.replace_race_tracers({});
        const std::array indices{std::byte{1}, std::byte{1}};
        const std::array alpha{std::byte{0x88}};
        mcr::render::NativeRaceEffectSprite sprite;
        sprite.frame = {2, 1, 0, 0, indices, alpha};
        sprite.palette = {0, 0x07e0};
        sprite.left = sprite.top = 130;
        sprite.vehicle_phase = 2;
        sprite.scene_depth = 20;
        renderer.replace_race_effect_sprites({sprite});
        const auto between = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        sprite.scene_depth = 40;
        renderer.replace_race_effect_sprites({sprite});
        const auto over = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        if (between[overlap + 2] <= std::max(between[overlap], between[overlap + 1]) ||
            over[overlap + 1] <= std::max(over[overlap], over[overlap + 2])) {
            std::cerr << "effect sprite and two opponents ignored signed depth\n";
            return false;
        }
        // A pickup has a positively biased depth but its sort flag is clear.
        // It must stay behind the same car even with the larger key.
        sprite.vehicle_phase = mcr::render::NativeRaceEffectSprite::ground_phase;
        renderer.replace_race_effect_sprites({sprite});
        if (overlap_color() != blue) {
            std::cerr << "Ground sprite covered a vehicle\n";
            return false;
        }
        sprite.vehicle_phase = 2;
        renderer.replace_race_effect_sprites({sprite});
        // A loose piece belongs between the blue car and the green
        // plume. Moving it across the plume must blend against green.
        mcr::render::NativeRaceDebris piece{
            35, true, {{130 * frame_width + 130, {0xf800, 0, 0xf800, 0}}}};
        renderer.replace_race_debris({piece});
        const auto behind_sprite = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        piece.scene_depth = 45;
        renderer.replace_race_debris({piece});
        bool blended = false;
        (void)capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {},
            [&](std::vector<std::uint16_t>& canvas, std::size_t) {
                blended = canvas.at(130 * frame_width + 130) == 0x7be0;
            });
        renderer.replace_race_debris({});
        if (behind_sprite != over || !blended) {
            std::cerr << "debris edge resolved against the wrong scene layer\n";
            return false;
        }
        // Equal signed keys reverse submission. A distinct key must take
        // priority over that tie rule, even with both pieces in one pass.
        auto first = piece, second = piece;
        first.pixels[0].samples.fill(0xf800);
        second.pixels[0].samples.fill(0x07e0);
        const auto debris_color = [&](std::int32_t depth) {
            second.scene_depth = depth;
            renderer.replace_race_debris({first, second});
            std::uint16_t color{};
            (void)capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {},
                [&](std::vector<std::uint16_t>& canvas, std::size_t) {
                    color = canvas.at(130 * frame_width + 130);
                });
            return color;
        };
        if (debris_color(45) != 0xf800 || debris_color(46) != 0x07e0) {
            std::cerr << "wrong order for overlapping debris\n";
            return false;
        }
        renderer.replace_race_debris({});
        bool saw_effect = false;
        const auto hud = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {},
            [&](std::vector<std::uint16_t>& canvas, std::size_t) {
                auto& pixel = canvas.at(130 * frame_width + 130);
                saw_effect = pixel == 0x07e0;
                pixel = 0xf800;
            });
        if (!saw_effect || hud[overlap] <= hud[overlap + 1]) {
            std::cerr << "rank overlay was obscured by a race effect\n";
            return false;
        }
        renderer.replace_race_effect_sprites({});
        // Reproduce the Hard course-0 frame, translated 20 rows upward
        // so this 460-row fixture can also hold the 20-row status strip.
        constexpr int road = frame_height - 20;
        auto runs = make_shadow_runs();
        runs.rows.resize(11);
        const mcr::render::NativeRaceShadow shadow{
            {{34518303, 454}, {38421664, 438}, {39999080, 447}, {36095719, 463}},
            runs, 438, 7U, std::nullopt};
        renderer.replace_race_opponents({opponent}, {shadow});
        mcr::render::NativeFrameOptions frame;
        frame.width = frame_width;
        frame.height = frame_height;
        frame.race_projection_preview = true;
        frame.show_texture_atlas = frame.show_native_wheels = false;
        frame.race_viewport_height = road;
        renderer.draw(mcr::render::OrbitCamera{}, frame);
        int width{}, height{};
        const auto clipped = renderer.read_rgba(width, height);
        const auto strip = static_cast<std::size_t>(road) * frame_width * 4U;
        if (clipped.size() != ahead.size() ||
            std::equal(clipped.begin(), clipped.begin() + strip, ahead.begin()) ||
            !std::equal(clipped.begin() + strip, clipped.end(), ahead.begin() + strip)) {
            std::cerr << "opponent shadow must darken the road and leave the HUD untouched\n";
            return false;
        }
        // A car beyond the left edge can leave only its shadow visible.
        // The next update must also discard the previous shadow.
        const mcr::render::NativeRaceShadow edge{
            {{-8 * 65536, 220}, {2 * 65536, 220}, {2 * 65536, 230}, {-8 * 65536, 230}},
            make_shadow_runs(), 0, 7U, std::uint16_t{0x2124}};
        renderer.replace_race_opponents({}, {edge});
        renderer.draw(mcr::render::OrbitCamera{}, frame);
        const auto edge_only = renderer.read_rgba(width, height);
        renderer.replace_race_opponents({});
        renderer.draw(mcr::render::OrbitCamera{}, frame);
        const auto cleared = renderer.read_rgba(width, height);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const auto at = (static_cast<std::size_t>(y) * width + x) * 4U;
                const bool changed = !std::equal(edge_only.begin() + at, edge_only.begin() + at + 4,
                                                 cleared.begin() + at);
                if (changed != (x < 2 && 220 <= y && y < 230)) {
                    std::cerr << "shadow-only viewport mismatch at " << x << ' ' << y << '\n';
                    return false;
                }
            }
        }
        return true;
    } catch (const std::exception& error) {
        std::cerr << "independent target material regression failed: " << error.what() << '\n';
        return false;
    }
}

[[nodiscard]] std::vector<mcr::render::NativeProjectedVertex> make_shadow(
    int center_x, int center_y, double heading) {
    constexpr int half_width = 56;
    constexpr int half_height = 50;
    const auto vertex = [](int x, int y) {
        return mcr::render::NativeProjectedVertex{
            x * 65'536, static_cast<std::int16_t>(y), 0, 0};
    };
    const std::array polygon{
        vertex(130 - half_width, 130 - half_height),
        vertex(130 + half_width, 130 - half_height),
        vertex(130 + half_width, 130 + half_height),
        vertex(130 - half_width, 130 + half_height)};
    constexpr std::array<float, 16> matrix{
        512, 0, 0, 0, 0, -256, 0, 0,
        0, 0, 1, 0, 0, 0, 0, 1};
    const auto source = mcr::render::make_native_drive_shadow_source(
        polygon, matrix, {130.0, 130.0}, {0.0, 0.0});
    if (!source) throw std::runtime_error("invalid shadow source");
    const auto pose = mcr::render::pose_native_drive_shadow(
        *source, heading, {static_cast<double>(center_x),
                           static_cast<double>(center_y)});
    if (!pose) throw std::runtime_error("invalid shadow pose");
    return pose->polygon;
}

[[nodiscard]] bool run_target_shadow_regression() {
    try {
        mcr::render::NativeRenderer renderer(
            {"MCR controlled target shadow", frame_width, frame_height, true});
        renderer.replace_scene(make_mesh(true), {});
        renderer.replace_background_rgb565(frame_width, frame_height,
            std::vector<std::uint16_t>(frame_width * frame_height, background_rgb565));
        mcr::render::NativeRaceGhost ghost;
        ghost.projection = make_projection(0.0, 50, 130);
        ghost.opaque = true;
        renderer.replace_race_ghost(ghost);
        const auto clear = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        ghost.shadow = mcr::render::NativeRaceShadow{
            make_shadow(300, 130, 0.0), make_shadow_runs(), 0, 1U, std::uint16_t{0x2924}};
        renderer.replace_race_ghost(ghost);
        const auto shadow = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        const auto index = (static_cast<std::size_t>(130) * frame_width + 300U) * 4U;
        if (clear[index] == shadow[index]) {
            std::cerr << "controlled target shadow did not alter its background\n";
            return false;
        }
        renderer.clear_race_ghost();
        const auto removed = capture_frame(renderer, make_projection(0.0, 130, 130), nullptr, {});
        if (removed[index] != clear[index]) {
            std::cerr << "controlled target shadow survived target removal\n";
            return false;
        }
        return true;
    } catch (const std::exception& error) {
        std::cerr << "controlled target shadow regression failed: " << error.what() << '\n';
        return false;
    }
}

[[nodiscard]] mcr::render::VehicleMesh make_body_with_wheels() {
    mcr::render::VehicleMesh mesh;
    mesh.source_vertices = {
        {-140, -80, 0}, {-140, 80, 0}, {140, 80, 0}, {140, -80, 0},
    };
    mesh.source_bounds = {{-140, -80, 0}, {140, 80, 0}};
    mesh.display_center = {0.0, 0.0, 0.0};
    mesh.display_scale = 1.0;
    mesh.display_minimum = {-1.0, -1.0, -1.0};
    mesh.display_maximum = {1.0, 1.0, 1.0};
    mesh.triangle_count = 2U;
    mesh.triangle_indices = {0U, 1U, 2U, 0U, 2U, 3U};

    mcr::render::VehicleFace body;
    body.vertex_indices = {0U, 1U, 2U, 3U};
    body.raw_color_components = {255U, 255U, 255U};
    body.corner_count = 4U;
    body.texture_selector = 0xffU;
    mesh.faces.push_back(body);

    mcr::render::NativeWheelAssembly wheels;
    for (std::size_t group = 0U; group < wheels.wheels.size(); ++group) {
        const auto wheel_id = static_cast<std::uint8_t>(group + 1U);
        const auto x = (group % 2U) == 0U ? 40.0 : 380.0;
        const auto y = group < 2U ? 200.0 : 280.0;
        const auto vertex_base = static_cast<std::uint32_t>(group * 16U);
        const std::array<std::array<double, 3U>, 4U> corners{{
            {{x, y, 0.0}}, {{x, y + 40.0, 0.0}},
            {{x + 40.0, y + 40.0, 0.0}}, {{x + 40.0, y, 0.0}},
        }};
        for (std::size_t corner = 0U; corner < corners.size(); ++corner) {
            wheels.vertices[vertex_base + corner] = {corners[corner], wheel_id};
        }
        for (std::size_t vertex = corners.size(); vertex < 16U; ++vertex) {
            wheels.vertices[vertex_base + vertex] = {corners[0U], wheel_id};
        }
        for (std::size_t face = 0U; face < 13U; ++face) {
            wheels.faces[group * 13U + face] = {
                {vertex_base, vertex_base + 1U, vertex_base + 2U,
                 vertex_base + 3U},
                4U, wheel_id, 0xffU,
            };
        }
    }
    mesh.native_wheels = std::move(wheels);
    return mesh;
}

[[nodiscard]] std::vector<mcr::render::NativePickerProjectedVertex>
make_body_and_wheel_projection() {
    struct ProjectedPoint {
        int x{};
        int y{};
        int z{};
    };
    constexpr std::array<ProjectedPoint, 4U> body{{
        {320, 140, 1}, {320, 320, 1},
        {900, 320, 1}, {900, 140, 1},
    }};
    std::vector<mcr::render::NativePickerProjectedVertex> vertices;
    vertices.reserve(4U + 64U);
    const auto append = [&](const ProjectedPoint& point) {
        vertices.push_back({point.x * 65'536, point.z * 65'536,
                            static_cast<std::int16_t>(point.y)});
    };
    for (const auto& point : body) append(point);

    for (std::size_t group = 0U; group < 4U; ++group) {
        const auto x = (group % 2U) == 0U ? 80 : 760;
        const auto y = group < 2U ? 190 : 270;
        // Groups 1 and 3 sit outside the body. Group 2 is in front of the
        // body, while group 4 is behind it. A whole-side depth selector would
        // incorrectly discard groups 1 and 3 together.
        constexpr std::array<int, 4U> wheel_depths{0, 2, 0, 0};
        const auto wheel_z = wheel_depths[group];
        const std::array<ProjectedPoint, 4U> corners{{
            {x, y, wheel_z}, {x, y + 40, wheel_z},
            {x + 80, y + 40, wheel_z}, {x + 80, y, wheel_z},
        }};
        for (std::size_t corner = 0U; corner < corners.size(); ++corner) {
            append(corners[corner]);
        }
        for (std::size_t vertex = corners.size(); vertex < 16U; ++vertex) {
            append(corners[0U]);
        }
    }
    return vertices;
}

[[nodiscard]] bool run_wheel_occlusion_regression() {
    try {
        auto mesh = make_body_with_wheels();
        for (auto& face : mesh.faces) {
            // Keep the body bright so the dark generated wheel faces can be
            // identified from the rendered image without using test colors
            // that resemble the viewer's tire material.
            face.raw_color_components = {255U, 255U, 255U};
        }
        mcr::render::NativeRenderer renderer(
            {"MCR wheel/body compositing regression", frame_width,
             frame_height, true});
        renderer.replace_scene(mesh, {});
        renderer.replace_background_rgb565(
            frame_width, frame_height,
            std::vector<std::uint16_t>(
                static_cast<std::size_t>(frame_width) * frame_height,
                0xffffU));
        mcr::render::NativePickerProjection projection;
        projection.bounds = {0, 0, frame_width * 2, frame_height};
        projection.vertices = make_body_and_wheel_projection();
        renderer.replace_race_projection(projection, true);

        mcr::render::NativeFrameOptions frame;
        frame.width = frame_width;
        frame.height = frame_height;
        frame.show_texture_atlas = false;
        frame.backface_culling = true;
        frame.race_projection_preview = true;
        frame.show_native_wheels = false;
        renderer.draw(mcr::render::OrbitCamera{}, frame);
        int body_width = 0;
        int body_height = 0;
        const auto body_only = renderer.read_rgba(body_width, body_height);
        if (body_width != frame_width || body_height != frame_height) {
            std::cerr << "wheel regression body-only frame has unexpected size\n";
            return false;
        }

        frame.show_native_wheels = true;
        renderer.draw(mcr::render::OrbitCamera{}, frame);
        int wheel_width = 0;
        int wheel_height = 0;
        const auto with_wheels = renderer.read_rgba(wheel_width, wheel_height);
        if (wheel_width != frame_width || wheel_height != frame_height) {
            std::cerr << "wheel regression frame has unexpected size\n";
            return false;
        }

        std::size_t total_visible_wheel_pixels = 0U;
        for (std::size_t group = 0U; group < 4U; ++group) {
            const auto left = (group % 2U) == 0U ? 40 : 380;
            const auto top = group < 2U ? 190 : 270;
            const auto right = left + 40;
            const auto bottom = top + 40;
            std::size_t visible_wheel_pixels = 0U;
            for (auto y = top; y < bottom; ++y) {
                for (auto x = left; x < right; ++x) {
                    const auto pixel = static_cast<std::size_t>(y) *
                                           static_cast<std::size_t>(frame_width) +
                                       static_cast<std::size_t>(x);
                    const auto offset = pixel * 4U;
                    const bool body_is_bright = body_only[offset] > 150U &&
                        body_only[offset + 1U] > 150U &&
                        body_only[offset + 2U] > 150U;
                    const bool wheel_is_dark = with_wheels[offset] < 60U &&
                        with_wheels[offset + 1U] < 60U &&
                        with_wheels[offset + 2U] < 60U;
                    if (body_is_bright && wheel_is_dark) {
                        ++visible_wheel_pixels;
                    }
                }
            }
            const bool should_be_visible = group != 3U;
            if ((should_be_visible && visible_wheel_pixels < 100U) ||
                (!should_be_visible && visible_wheel_pixels != 0U)) {
                std::cerr << "wheel group " << group + 1U
                          << " has unexpected per-pixel visibility: visible="
                          << visible_wheel_pixels << '\n';
                return false;
            }
            total_visible_wheel_pixels += visible_wheel_pixels;
        }
        std::cout << "PASS: generic renderer depth-buffer fixture hides the"
                  << " wheel behind the body; visible dark pixels="
                  << total_visible_wheel_pixels << '\n';
        return true;
    } catch (const std::exception& error) {
        std::cerr << "wheel/body compositing regression failed: "
                  << error.what() << '\n';
        return false;
    }
}

[[nodiscard]] bool rgb_differs(const std::vector<std::uint8_t>& left,
                               const std::vector<std::uint8_t>& right,
                               std::size_t pixel) {
    const auto offset = pixel * 4U;
    return left[offset] != right[offset] ||
           left[offset + 1U] != right[offset + 1U] ||
           left[offset + 2U] != right[offset + 2U];
}

[[nodiscard]] bool run_pose_sequence(bool enable_shadow) {
    try {
        const auto body_mesh = make_mesh(true);
        mcr::render::NativeRenderer renderer(
            {"MCR packed-pixel ghosting regression", frame_width, frame_height, true});
        mcr::render::NativeRenderer reference_renderer(
            {"MCR packed-pixel background reference", frame_width, frame_height, true});
        renderer.replace_scene(body_mesh, {});
        // Keep a valid drawable mesh for scene construction, but place its
        // projected geometry outside the raster in the reference renderer.
        reference_renderer.replace_scene(body_mesh, {});
        const std::vector<std::uint16_t> background(
            static_cast<std::size_t>(frame_width) *
                static_cast<std::size_t>(frame_height),
            background_rgb565);
        renderer.replace_background_rgb565(frame_width, frame_height, background);
        reference_renderer.replace_background_rgb565(
            frame_width, frame_height, background);
        const auto shadow_runs = enable_shadow ? make_shadow_runs()
                                               : mcr::render::NativeVisibilityRuns{};

        constexpr std::array<double, 5U> headings{{
            0.0,
            std::numbers::pi_v<double> / 2.0,
            0.0,
            std::numbers::pi_v<double> / 2.0,
            0.0,
        }};
        std::vector<std::unique_ptr<mcr::render::NativeRenderer>>
            expected_renderers;
        expected_renderers.reserve(headings.size());
        for (std::size_t index = 0U; index < headings.size(); ++index) {
            auto expected_renderer = std::make_unique<mcr::render::NativeRenderer>(
                mcr::render::NativeRendererConfig{
                    "MCR current-pose reference", frame_width, frame_height, true});
            expected_renderer->replace_scene(body_mesh, {});
            expected_renderer->replace_background_rgb565(
                frame_width, frame_height, background);
            expected_renderers.push_back(std::move(expected_renderer));
        }
        std::vector<std::uint8_t> previous_body_mask;
        std::size_t transition_count = 0U;
        std::size_t checked_old_only_pixels = 0U;
        std::size_t checked_shadow_background_pixels = 0U;

        for (std::size_t pose_index = 0U; pose_index < headings.size();
             ++pose_index) {
            const auto center_x = 130 + static_cast<int>(pose_index % 2U) * 2;
            const auto center_y = 130;
            const auto projection = make_projection(
                headings[pose_index], center_x, center_y);
            const auto shadow = enable_shadow
                ? make_shadow(center_x, center_y, headings[pose_index])
                : std::vector<mcr::render::NativeProjectedVertex>{};
            const auto* runs = enable_shadow ? &shadow_runs : nullptr;
            const auto background_only_projection = make_projection(
                headings[pose_index], frame_width + 100, center_y);
            const auto reference = capture_frame(
                reference_renderer, background_only_projection, runs, shadow);
            const auto actual = capture_frame(renderer, projection, runs, shadow);
            const auto expected = capture_frame(
                *expected_renderers[pose_index], projection, runs, shadow);
            if (enable_shadow && pose_index == 0U) {
                const auto changed_background_pixels = static_cast<std::size_t>(
                    std::count_if(reference.begin(), reference.end(),
                        [](std::uint8_t channel) { return channel != 255U; }));
                if (changed_background_pixels == 0U) {
                    std::cerr << "shadow-enabled reference did not alter the background\n";
                    return false;
                }
            }
            if (pose_index < 2U) {
                if (const auto* capture_dir =
                        std::getenv("MCR_GHOSTING_CAPTURE_DIR")) {
                    const std::filesystem::path directory(capture_dir);
                    const auto shadow_label = enable_shadow
                        ? "shadow-enabled-" : "shadow-disabled-";
                    const auto pose_label = pose_index == 0U
                        ? "pose-a" : "pose-b";
                    const auto prefix = std::string(shadow_label) + pose_label;
                    write_ppm(directory / (prefix +
                                           (pose_index == 0U
                                                ? "-initial.ppm"
                                                : "-sequential.ppm")), actual);
                    if (pose_index == 1U) {
                        write_ppm(directory / (prefix +
                                               "-current-geometry-reference.ppm"),
                                  expected);
                        write_ppm(directory / (prefix +
                                               "-background-reference.ppm"),
                                  reference);
                    }
                }
            }
            std::vector<std::uint8_t> body_mask(
                static_cast<std::size_t>(frame_width) *
                static_cast<std::size_t>(frame_height), 0U);
            std::size_t current_body_pixels = 0U;
            std::size_t bad_current_geometry_pixels = 0U;
            std::size_t bad_uncovered_background_pixels = 0U;
            for (std::size_t pixel = 0U; pixel < body_mask.size(); ++pixel) {
                body_mask[pixel] = rgb_differs(expected, reference, pixel) ? 1U : 0U;
                current_body_pixels += body_mask[pixel] != 0U ? 1U : 0U;
                if (body_mask[pixel] != 0U) {
                    bad_current_geometry_pixels +=
                        rgb_differs(actual, expected, pixel) ? 1U : 0U;
                } else {
                    bad_uncovered_background_pixels +=
                        rgb_differs(actual, reference, pixel) ? 1U : 0U;
                }
            }
            if (current_body_pixels < 100U) {
                std::cerr << "pose " << pose_index
                          << " produced insufficient body-only pixels: "
                          << current_body_pixels << '\n';
                return false;
            }
            if (bad_current_geometry_pixels != 0U ||
                bad_uncovered_background_pixels != 0U) {
                std::cerr << "pose " << pose_index
                          << " did not match its isolated references: current_geometry="
                          << bad_current_geometry_pixels
                          << " uncovered_background="
                          << bad_uncovered_background_pixels << '\n';
                return false;
            }

            if (pose_index != 0U) {
                std::size_t old_only_pixels = 0U;
                std::size_t bad_old_pixels = 0U;
                std::size_t shadowed_old_pixels = 0U;
                std::vector<std::uint8_t> old_only_mask(
                    static_cast<std::size_t>(frame_width) * frame_height * 4U,
                    0U);
                std::vector<std::uint8_t> old_only_residual_mask(
                    static_cast<std::size_t>(frame_width) * frame_height * 4U,
                    0U);
                for (std::size_t pixel = 0U; pixel < body_mask.size(); ++pixel) {
                    if (previous_body_mask[pixel] == 0U || body_mask[pixel] != 0U)
                        continue;
                    ++old_only_pixels;
                    const bool residual = rgb_differs(actual, reference, pixel);
                    if (residual) ++bad_old_pixels;
                    const auto mask_offset = pixel * 4U;
                    old_only_mask[mask_offset] = 255U;
                    old_only_mask[mask_offset + 1U] = 255U;
                    old_only_mask[mask_offset + 2U] = 255U;
                    old_only_mask[mask_offset + 3U] = 255U;
                    if (residual) {
                        old_only_residual_mask[mask_offset] = 255U;
                        old_only_residual_mask[mask_offset + 3U] = 255U;
                    }
                    const auto offset = pixel * 4U;
                    if (reference[offset] != 255U ||
                        reference[offset + 1U] != 255U ||
                        reference[offset + 2U] != 255U) {
                        ++shadowed_old_pixels;
                    }
                }
                if (pose_index == 1U) {
                    if (const auto* capture_dir =
                            std::getenv("MCR_GHOSTING_CAPTURE_DIR")) {
                        const std::filesystem::path directory(capture_dir);
                        const auto shadow_label = enable_shadow
                            ? "shadow-enabled-" : "shadow-disabled-";
                        write_ppm(directory / (std::string(shadow_label) +
                                               "pose-a-only-mask.ppm"),
                                  old_only_mask);
                        write_ppm(directory / (std::string(shadow_label) +
                                               "pose-a-only-residual-mask.ppm"),
                                  old_only_residual_mask);
                    }
                }
                if (old_only_pixels < 40U || bad_old_pixels != 0U) {
                    std::cerr << "pose transition " << pose_index - 1U
                              << " -> " << pose_index
                              << " left stale body pixels: old_only="
                              << old_only_pixels << " residual=" << bad_old_pixels
                              << " shadowed_underlay=" << shadowed_old_pixels << '\n';
                    return false;
                }
                transition_count += 1U;
                checked_old_only_pixels += old_only_pixels;
                checked_shadow_background_pixels += shadowed_old_pixels;
            }
            previous_body_mask = std::move(body_mask);
        }
        if (transition_count != headings.size() - 1U ||
            (enable_shadow && checked_shadow_background_pixels == 0U)) {
            std::cerr << "sequence coverage incomplete: transitions="
                      << transition_count << " old_only_pixels="
                      << checked_old_only_pixels << " shadowed_underlay="
                      << checked_shadow_background_pixels << '\n';
            return false;
        }
        std::cout << "PASS: " << (enable_shadow ? "shadowed" : "shadow-disabled")
                  << " sequential body poses replaced prior-only pixels across "
                  << transition_count << " transitions; old-only pixels checked="
                  << checked_old_only_pixels << " shadowed background pixels="
                  << checked_shadow_background_pixels << '\n';
        return true;
    } catch (const std::exception& error) {
        std::cerr << "renderer ghosting regression failed: " << error.what()
                  << '\n';
        return false;
    }
}

[[nodiscard]] bool run_split_view_beam_depth_regression() try {
    constexpr int canvas_height = 480;
    constexpr std::uint16_t beam_color = 0x07e0U;
    mcr::render::NativeRenderer renderer({"Split viewport beam depth", frame_width, canvas_height, true});
    const auto mesh = make_mesh(true);
    const mcr::render::DiagnosticMaterial material{};
    renderer.replace_scene(mesh, material);
    const std::array scenes{mcr::render::NativeRaceOpponentScene{&mesh, &material}};
    renderer.replace_race_opponent_scenes(scenes);
    renderer.replace_background_rgb565(frame_width, canvas_height,
        std::vector<std::uint16_t>(frame_width * canvas_height, background_rgb565));
    // Split view draws both cars as scene entries. Keep the separate owner
    // projection outside the canvas so it does not affect these samples.
    renderer.replace_race_projection(make_projection(0.0, 2000, 2000), true);

    mcr::render::NativeRaceOpponent first, second;
    first.scene_depth = 30;
    first.projection = make_projection(0.0, 300, 130);
    second.scene_depth = 50;
    second.projection = make_projection(0.0, 380, 130);
    renderer.replace_race_opponents({first, second});

    mcr::render::NativeRaceWeaponQuad beam;
    beam.width = frame_width;
    beam.height = canvas_height;
    beam.vertices = {{{290 << 16, 125}, {390 << 16, 125},
                      {390 << 16, 135}, {290 << 16, 135}}};
    beam.lookup.alpha.fill(8);
    beam.palette.fill(beam_color);

    std::array<std::uint16_t, 2> samples{};
    mcr::render::NativeFrameOptions frame;
    frame.width = frame_width;
    frame.height = canvas_height;
    frame.race_projection_preview = true;
    frame.show_texture_atlas = frame.show_native_wheels = false;
    frame.race_viewport_height = 220;
    frame.race_viewport = mcr::render::NativeRaceViewport{0, 20, 320, 220, 20, 0, 0, 3};
    // A 320-column view crops 160 columns from the left of the race surface.
    frame.race_hud = [&](std::vector<std::uint16_t>& canvas, std::size_t) {
        samples = {canvas.at(150 * frame_width + 140), canvas.at(150 * frame_width + 220)};
    };
    const mcr::render::OrbitCamera camera{};
    renderer.draw(camera, frame);
    const auto cars = samples;
    if (std::any_of(cars.begin(), cars.end(), [](auto pixel) {
            return pixel == beam_color || pixel == background_rgb565;
        }))
        throw std::runtime_error("beam fixture did not cover both cars");

    struct Case {
        int depth;
        std::array<std::uint16_t, 2> expected;
    };
    const std::array cases{Case{-1, cars}, Case{20, cars},
                          Case{40, {beam_color, cars[1]}}, Case{60, {beam_color, beam_color}}};
    for (const auto& test : cases) {
        beam.scene_depth = test.depth;
        renderer.replace_race_weapon_quads({beam});
        renderer.draw(camera, frame);
        if (samples != test.expected)
            throw std::runtime_error("beam covered the wrong car at depth " + std::to_string(test.depth));
    }
    renderer.replace_race_weapon_quads({});
    renderer.draw(camera, frame);
    if (samples != cars)
        throw std::runtime_error("beam pixels survived removal");
    return true;
} catch (const std::exception& error) {
    std::cerr << "split viewport beam regression failed: " << error.what() << '\n';
    return false;
}

} // namespace

int main() {
    const auto shadow_disabled = run_pose_sequence(false);
    const auto shadow_enabled = run_pose_sequence(true);
    const auto wheel_occlusion = run_wheel_occlusion_regression();
    const auto visibility_shadow = run_vehicle_visibility_shadow_regression();
    const auto target_material = run_independent_target_material_regression();
    const auto target_shadow = run_target_shadow_regression();
    const auto beam_depth = run_split_view_beam_depth_regression();
    return shadow_disabled && shadow_enabled && wheel_occlusion && visibility_shadow &&
           target_material && target_shadow && beam_depth ? 0 : 1;
}

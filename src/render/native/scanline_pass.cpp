#include "face_rasterizer.hpp"
#include "renderer_impl.hpp"

#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_ghost_blend.hpp"
#include "mcr/render/orbit_camera.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

namespace mcr::render {
namespace {

void draw_effect(std::vector<std::uint16_t> &pixels, int width, int height,
                 const NativeRaceEffectSprite &sprite) {
    if (!composite_original_weapon_sprite(
            pixels, width, height, sprite.frame, sprite.palette, sprite.left, sprite.top,
            sprite.layer, sprite.visibility ? &*sprite.visibility : nullptr, sprite.shadow_palette))
        throw std::runtime_error("race effect sprite rejected its frame buffer");
}

} // namespace

void NativeRenderer::Impl::prepare_ground(int surface_width, int surface_height, int world_height,
                                          bool race_projection_enabled,
                                          std::uint16_t background_pixel) {
    auto &resolved_pixels = scanline_resolved_pixels;
    const auto pixel_count =
        static_cast<std::size_t>(surface_width) * static_cast<std::size_t>(surface_height);
    if (background_pixels.empty()) {
        resolved_pixels.assign(pixel_count, background_pixel);
    } else if (background_width == static_cast<std::size_t>(surface_width) &&
               background_height == static_cast<std::size_t>(surface_height) &&
               background_pixels.size() == pixel_count) {
        // The race viewport normally uses the course raster at its native
        // size. A contiguous copy is identical to the scaled path below
        // and avoids per-pixel integer divisions on every frame.
        resolved_pixels.resize(pixel_count);
        std::copy(background_pixels.begin(), background_pixels.end(), resolved_pixels.begin());
    } else {
        resolved_pixels.assign(pixel_count, background_pixel);
        for (int y = 0; y < surface_height; ++y) {
            const auto background_y = std::min(static_cast<std::size_t>(y) * background_height /
                                                   static_cast<std::size_t>(surface_height),
                                               background_height - 1U);
            for (int x = 0; x < surface_width; ++x) {
                const auto background_x = std::min(static_cast<std::size_t>(x) * background_width /
                                                       static_cast<std::size_t>(surface_width),
                                                   background_width - 1U);
                const auto pixel =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(surface_width) +
                    static_cast<std::size_t>(x);
                resolved_pixels[pixel] =
                    background_pixels[background_y * background_width + background_x];
            }
        }
    }
    // The background may include HUD rows below the world viewport.
    // Shadow visibility runs and car projections cover the world only.
    if (world_height <= 0 || world_height > surface_height)
        throw std::runtime_error("invalid race viewport height");
    auto world_pixels =
        std::span(resolved_pixels).first(static_cast<std::size_t>(world_height) * surface_width);
    if (race_projection_enabled) {
        const auto draw_shadow = [&](const NativeRaceShadow &shadow) {
            if (!apply_native_ground_shadow_rgb565(world_pixels, surface_width, world_height,
                                                   shadow.polygon, shadow.visibility, shadow.top,
                                                   shadow.mask, shadow.flat_color))
                throw std::runtime_error("race ground shadow exceeds its bounded surface or runs");
        };
        if (race_ghost && race_ghost->shadow) draw_shadow(*race_ghost->shadow);
        for (const auto &shadow : race_opponent_shadows) draw_shadow(shadow);
        if (ground_shadow) draw_shadow(*ground_shadow);
        for (const auto &sprite : race_effect_sprites)
            if (sprite.vehicle_phase == NativeRaceEffectSprite::ground_phase)
                draw_effect(resolved_pixels, surface_width, surface_height, sprite);
    }
    // FUN_00423c50 pass order: terrain + skids (0x423cbb) -> ground shadows
    // (0x423dbc) -> smoke/dust ribbons (0x424093) -> vehicle bodies (0x42410a).
    if (race_projection_enabled && !race_smoke_ribbons.empty() &&
        !composite_native_smoke_ribbons_rgb565(resolved_pixels, surface_width, surface_height,
                                               race_smoke_ribbons, race_smoke_noise_table)) {
        throw std::runtime_error("race smoke/dust ribbons could not be composited into the frame");
    }
}

void NativeRenderer::Impl::draw_scanline_preview(
    const std::array<float, 16> &mvp, const OrbitCamera &camera,
    const NativePickerProjection *race_projection_input, bool race_clipping_succeeded,
    int viewport_x, int viewport_y, int viewport_width, int viewport_height,
    int display_viewport_width, int display_viewport_height, bool backface_culling,
    bool reverse_scanline_winding, bool show_native_wheels,
    const NativePickerProjection *picker_vehicle, const NativeRaceHud &race_hud,
    const NativeRaceViewport *race_viewport) {
    const auto setup_start = profiling_enabled ? std::chrono::steady_clock::now()
                                               : std::chrono::steady_clock::time_point{};
    scanline_native_viewport_clipping_succeeded = false;

    const bool race_projection_enabled = race_projection_input != nullptr;
    const auto surface_width = race_projection_enabled && background_texture != 0U
                                   ? static_cast<int>(background_width)
                                   : viewport_width;
    const auto surface_height = race_projection_enabled && background_texture != 0U
                                    ? static_cast<int>(background_height)
                                    : viewport_height;
    const auto render_width = surface_width * 2;
    const int race_rows = race_projection_enabled ? race_projection_input->vertical_samples : 1;
    const auto render_height =
        race_projection_enabled ? surface_height * race_rows : surface_height * 2;
    if (surface_width <= 0 || surface_height <= 0 ||
        surface_width > std::numeric_limits<std::int16_t>::max() / 2 ||
        render_height > std::numeric_limits<std::int16_t>::max()) {
        throw std::runtime_error("native scanline preview viewport exceeds signed coordinates");
    }
    std::optional<NativePickerProjection> native_projection;
    double native_min_z = 0.0;
    double native_max_z = 0.0;
    if (race_projection_enabled) {
        native_projection = *race_projection_input;
        scanline_native_viewport_clipping_succeeded = race_clipping_succeeded;
    } else if (camera.native_picker_view_enabled()) {
        auto result = picker_vehicle ? NativePickerProjectionResult{*picker_vehicle}
                                     : project_native_picker_geometry(
                                           scene->projection_vertices,
                                           native_picker_transform_coefficients_8_8(
                                               camera.native_picker_transform_angle_degrees()),
                                           2);
        if (const auto *projection = std::get_if<NativePickerProjection>(&result)) {
            native_projection = *projection;
            // The picker draw routine (0x402303..0x402330) passes half the
            // control size to FUN_00413700 as the model origin.
            const auto offset_x = viewport_width / 2;
            const auto offset_y = viewport_height / 2;
            scanline_native_viewport_clipping_succeeded = apply_native_picker_viewport_mode2(
                *native_projection, viewport_width, viewport_height, offset_x, offset_y);
        } else {
            throw std::runtime_error("native picker projection has no source vertices");
        }
    }
    if (native_projection) {
        if (native_projection->vertices.empty()) {
            throw std::runtime_error("native projected geometry has no vertices");
        }
        native_min_z = std::numeric_limits<double>::infinity();
        native_max_z = -std::numeric_limits<double>::infinity();
        for (const auto &vertex : native_projection->vertices) {
            const auto z = static_cast<double>(vertex.z_16_16) / 65'536.0;
            native_min_z = std::min(native_min_z, z);
            native_max_z = std::max(native_max_z, z);
        }
    }
    const auto pixel_count =
        static_cast<std::size_t>(surface_width) * static_cast<std::size_t>(surface_height);
    const auto render_pixel_count =
        static_cast<std::size_t>(render_width) * static_cast<std::size_t>(render_height);
    auto &rgba = scanline_frame_rgba;
    rgba.resize(pixel_count * 4U);
    auto &covered = scanline_covered;
    covered.assign(render_pixel_count, 0U);
    auto &depth = scanline_depth;
    depth.assign(render_pixel_count, 1.0);
    auto &supersample_pixels = scanline_supersample_pixels;
    if (race_projection_enabled) {
        // Coverage gates every read during the mode-1 resolve, so this
        // path can retain the allocation without clearing unused colors.
        supersample_pixels.resize(render_pixel_count);
    } else {
        supersample_pixels.assign(render_pixel_count, 0U);
    }
    const auto pixel_format = observed_wine_rgb565_pixel_format();
    const auto background_pixel = pack_native_rgb_to_16(pixel_format, {14U, 18U, 23U});
    auto &resolved_pixels = scanline_resolved_pixels;
    const int world_height = race_projection_enabled ? viewport_height : surface_height;
    prepare_ground(surface_width, surface_height, world_height, race_projection_enabled,
                   background_pixel);

    scanline_geometry_pixels = 0U;
    scanline_visible_geometry_spans = 0U;

    const auto face_raster_start = profiling_enabled ? std::chrono::steady_clock::now()
                                                     : std::chrono::steady_clock::time_point{};
    if (profiling_enabled) {
        profile.scanline_setup_cpu_nanoseconds += elapsed_nanoseconds(setup_start);
    }
    // Both original paths sort faces and keep no per-pixel depth.
    const bool painter_order = race_projection_enabled || picker_vehicle != nullptr;
    const FaceRasterizer rasterizer{
        .mvp = mvp,
        .backface_culling = backface_culling,
        .reverse_scanline_winding = reverse_scanline_winding,
        .show_native_wheels = show_native_wheels,
        .race_projection_enabled = race_projection_enabled,
        .painter_order = painter_order,
        .surface_width = surface_width,
        .surface_height = surface_height,
        .render_width = render_width,
        .render_height = render_height,
        .world_height = world_height,
        .race_rows = race_rows,
        .native_min_z = native_min_z,
        .native_max_z = native_max_z,
        .pixel_format = pixel_format,
        .covered = covered,
        .depth = depth,
        .supersample_pixels = supersample_pixels,
        .scanline_visible_geometry_spans = scanline_visible_geometry_spans,
    };
    // The ghost is resolved into the frame with its own blend, before or
    // after the player's car according to their draw order.
    const auto draw_ghost = [&] {
        const auto &ghost = *race_ghost;
        covered.assign(render_pixel_count, 0U);
        rasterizer.draw(race_ghost_scene ? race_ghost_scene.get() : scene.get(), &ghost.projection,
                        ghost.visibility ? &*ghost.visibility : nullptr, ghost.visibility_top,
                        ghost.visibility_mask, false);
        rasterizer.composite_car(resolved_pixels, ghost.opaque);
        covered.assign(render_pixel_count, 0U);
    };
    const auto draw_opponent = [&](const NativeRaceOpponent &opponent) {
        if (opponent.scene_index >= race_opponent_scenes.size() ||
            !race_opponent_scenes[opponent.scene_index]) {
            throw std::runtime_error("race opponent has no prepared model scene");
        }
        covered.assign(render_pixel_count, 0U);
        rasterizer.draw(race_opponent_scenes[opponent.scene_index].get(), &opponent.projection,
                        opponent.visibility ? &*opponent.visibility : nullptr,
                        opponent.visibility_top, opponent.visibility_mask, opponent.viewport_subject);
        rasterizer.composite_car(resolved_pixels, true);
    };
    const auto draw_weapon_quad = [&](const NativeRaceWeaponQuad &quad) {
        if (quad.width != surface_width || quad.height > surface_height ||
            !rasterize_original_weapon_visual_unoccluded(
                resolved_pixels, quad.width, quad.height, quad.vertices, quad.lookup,
                quad.palette, quad.hidden))
            throw std::runtime_error("deferred weapon quad rejected its frame buffer");
    };
    // FUN_00424610 merges flagged scene records using signed
    // depth. A puff or loose part can pass between two CPU vehicles.
    // Phase 1 is the gap between the QA ghost and the local car.
    enum class Kind { smoke, sprite, debris, mesh, tracer, opponent, quad };
    struct Entry {
        std::int32_t depth;
        Kind kind;
        std::size_t index;
    };
    std::array<std::vector<Entry>, 3> queues;
    const auto enqueue = [&](const auto &records, Kind kind, auto phase_of) {
        for (std::size_t i = 0; i < records.size(); ++i) {
            const auto &r = records[i];
            const auto phase = phase_of(r);
            if (kind == Kind::sprite && phase == NativeRaceEffectSprite::ground_phase) continue;
            // Split views have no separate player pass. All sorted records
            // share one depth order with all eight participant bodies.
            queues.at(race_viewport ? 0U : phase).push_back({r.scene_depth, kind, i});
        }
    };
    const auto phase = [](const auto &r) { return r.vehicle_phase; };
    const auto side = [](const auto &r) { return r.after_car ? 2U : 0U; };
    enqueue(race_sorted_smoke, Kind::smoke, phase);
    enqueue(race_effect_sprites, Kind::sprite, phase);
    enqueue(race_debris, Kind::debris, side);
    enqueue(race_weapon_meshes, Kind::mesh, side);
    enqueue(race_tracers, Kind::tracer, side);
    enqueue(race_opponents, Kind::opponent, [](const auto &r) { return r.over_player ? 2U : 0U; });
    if (race_viewport)
        enqueue(race_weapon_quads, Kind::quad, [](const auto &) { return 0U; });
    const auto draw_queue = [&](std::size_t index) {
        auto &entries = queues[index];
        std::stable_sort(entries.begin(), entries.end(),
                         [](const Entry &a, const Entry &b) { return a.depth < b.depth; });
        for (const auto &[depth, kind, i] : entries) {
            switch (kind) {
            case Kind::opponent: draw_opponent(race_opponents[i]); break;
            case Kind::quad: draw_weapon_quad(race_weapon_quads[i]); break;
            case Kind::sprite:
                draw_effect(resolved_pixels, surface_width, surface_height, race_effect_sprites[i]);
                break;
            case Kind::smoke:
                if (!composite_native_smoke_ribbons_rgb565(
                        resolved_pixels, surface_width, surface_height, race_sorted_smoke[i].quads,
                        race_smoke_noise_table))
                    throw std::runtime_error("sorted race smoke rejected its frame buffer");
                break;
            case Kind::debris:
                for (const auto &pixel : race_debris[i].pixels) {
                    auto &dst = resolved_pixels.at(pixel.index);
                    dst = native_opaque_car_2x2_rgb565(pixel.samples, dst);
                }
                break;
            case Kind::tracer:
                draw_original_tracer_line(resolved_pixels, surface_width, surface_width,
                                          world_height, 0, race_tracers[i].line);
                break;
            case Kind::mesh: {
                const auto &mesh = race_weapon_meshes[i];
                if (!rasterize_original_flat_weapon_mesh_mode1(
                        resolved_pixels, surface_width, surface_height, mesh.vertices, mesh.faces,
                        mesh.transform, mesh.orientation, mesh.light, mesh.origin,
                        mesh.visibility ? &*mesh.visibility : nullptr, mesh.visibility_top,
                        mesh.visibility_mask))
                    throw std::runtime_error("deferred weapon mesh rejected its frame buffer");
                break;
            }
            }
        }
    };
    const bool ghost_enabled = race_projection_enabled && race_ghost.has_value();
    if (ghost_enabled && !race_ghost->over_player) draw_ghost();
    if (race_projection_enabled) {
        draw_queue(0);
        if (!ghost_enabled || !race_ghost->over_player) draw_queue(1);
        if (!race_opponents.empty()) covered.assign(render_pixel_count, 0U);
    }
    rasterizer.draw(scene.get(), native_projection ? &*native_projection : nullptr,
                    race_visibility ? &*race_visibility : nullptr, race_visibility_top,
                    race_visibility_mask, true);

    if (profiling_enabled) {
        profile.face_raster_cpu_nanoseconds += elapsed_nanoseconds(face_raster_start);
    }
    const auto resolve_start = profiling_enabled ? std::chrono::steady_clock::now()
                                                 : std::chrono::steady_clock::time_point{};
    rasterizer.resolve_player(resolved_pixels, scanline_packed_pixels);
    if (race_projection_enabled) {
        const bool ghost_over = ghost_enabled && race_ghost->over_player;
        const bool save_player =
            ghost_over || std::any_of(race_opponents.begin(), race_opponents.end(),
                                      [](const NativeRaceOpponent &r) { return r.over_player; });
        std::vector<std::uint8_t> player_covered;
        if (save_player) player_covered = covered;
        if (ghost_over) draw_queue(1);
        draw_queue(2);
        if (ghost_over) draw_ghost();
        if (save_player) covered.swap(player_covered);
        if (!race_viewport)
            for (const auto &quad : race_weapon_quads)
                draw_weapon_quad(quad);
        if (race_viewport)
            compose_race_view(split_screen_pixels, resolved_pixels, *race_viewport);
        if (race_hud) {
            auto &surface = race_viewport ? split_screen_pixels : resolved_pixels;
            race_hud(surface, scanline_visible_geometry_spans);
            if (surface.size() != pixel_count)
                throw std::runtime_error("race HUD resized the surface");
        }
        if (race_viewport) {
            if (!race_viewport->last()) return;
            resolved_pixels.swap(split_screen_pixels);
        }
    }
    for (int y = 0; y < surface_height; ++y) {
        for (int x = 0; x < surface_width; ++x) {
            const auto pixel =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(surface_width) +
                static_cast<std::size_t>(x);
            const auto source_x = static_cast<std::size_t>(x) * 2U;
            const auto source_y =
                static_cast<std::size_t>(y) *
                (race_projection_enabled ? static_cast<std::size_t>(race_rows) : 2U);
            const auto source_row = source_y * static_cast<std::size_t>(render_width) + source_x;
            const bool pixel_covered =
                race_projection_enabled && race_rows == 1
                    ? (covered[source_row] != 0U || covered[source_row + 1U] != 0U)
                    : (covered[source_row] != 0U || covered[source_row + 1U] != 0U ||
                       covered[source_row + static_cast<std::size_t>(render_width)] != 0U ||
                       covered[source_row + static_cast<std::size_t>(render_width) + 1U] != 0U);
            if (pixel_covered) {
                ++scanline_geometry_pixels;
            }
            const auto color = unpack_observed_rgb565_from_16(resolved_pixels[pixel]);
            rgba[pixel * 4U] = color[0];
            rgba[pixel * 4U + 1U] = color[1];
            rgba[pixel * 4U + 2U] = color[2];
            rgba[pixel * 4U + 3U] = 255U;
        }
    }

    if (profiling_enabled) {
        profile.scanline_resolve_cpu_nanoseconds += elapsed_nanoseconds(resolve_start);
    }
    upload_frame(viewport_x, viewport_y, display_viewport_width, display_viewport_height,
                 surface_width, surface_height);
}

void NativeRenderer::Impl::upload_frame(int viewport_x, int viewport_y, int display_viewport_width,
                                        int display_viewport_height, int surface_width,
                                        int surface_height) {
    const auto &rgba = scanline_frame_rgba;
    const auto texture_upload_start = profiling_enabled ? std::chrono::steady_clock::now()
                                                        : std::chrono::steady_clock::time_point{};
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, scanline_frame_texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (scanline_frame_texture_width == surface_width &&
        scanline_frame_texture_height == surface_height) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, surface_width, surface_height, GL_RGBA,
                        GL_UNSIGNED_BYTE, rgba.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, surface_width, surface_height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, rgba.data());
        scanline_frame_texture_width = surface_width;
        scanline_frame_texture_height = surface_height;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (profiling_enabled) {
        profile.scanline_texture_upload_cpu_nanoseconds +=
            elapsed_nanoseconds(texture_upload_start);
        ++profile.scanline_texture_uploads;
    }
    glUseProgram(scanline_frame_program);
    glUniform1i(glGetUniformLocation(scanline_frame_program, "uFrame"), 0);
    glViewport(viewport_x, viewport_y, display_viewport_width, display_viewport_height);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glBindVertexArray(texture_vao);
    const std::array<TextureVertex, 4> quad{{
        {{-1.0F, -1.0F}, {0.0F, 1.0F}},
        {{1.0F, -1.0F}, {1.0F, 1.0F}},
        {{1.0F, 1.0F}, {1.0F, 0.0F}},
        {{-1.0F, 1.0F}, {0.0F, 0.0F}},
    }};
    glBindBuffer(GL_ARRAY_BUFFER, texture_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    static_cast<GLsizeiptr>(quad.size() * sizeof(TextureVertex)), quad.data());
    draw_elements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    if (profiling_enabled) ++profile.scanline_frames;
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glUseProgram(0);
}

} // namespace mcr::render

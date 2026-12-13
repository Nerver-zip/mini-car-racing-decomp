#include "native/renderer_impl.hpp"

#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace mcr::render {

namespace {

[[nodiscard]] std::array<float, 16> multiply(const std::array<float, 16> &a,
                                             const std::array<float, 16> &b) {
    std::array<float, 16> result{};
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t k = 0; k < 4; ++k) {
                result[column * 4 + row] += a[k * 4 + row] * b[column * 4 + k];
            }
        }
    }
    return result;
}

} // namespace

NativeRenderer::NativeRenderer(const NativeRendererConfig &config)
    : impl_(std::make_unique<Impl>(config)) {}
NativeRenderer::~NativeRenderer() = default;
NativeRenderer::NativeRenderer(NativeRenderer &&) noexcept = default;
NativeRenderer &NativeRenderer::operator=(NativeRenderer &&) noexcept = default;

SDL_Window *NativeRenderer::window() const noexcept {
    return impl_ == nullptr ? nullptr : impl_->window;
}

std::string NativeRenderer::graphics_description() const {
    return impl_ == nullptr ? std::string{} : impl_->graphics_info;
}

void NativeRenderer::replace_race_projection(const NativePickerProjection &projection,
                                             bool viewport_clipping_succeeded) {
    if (projection.vertices.empty() || projection.bounds.width <= 0 ||
        projection.bounds.height <= 0) {
        throw std::invalid_argument("race projection must have visible bounds and vertices");
    }
    if (impl_->scene == nullptr ||
        projection.vertices.size() != impl_->scene->projection_vertices.size()) {
        throw std::invalid_argument(
            "race projection must match the loaded vehicle projection vertices");
    }
    impl_->race_projection = projection;
    impl_->race_projection_clipping_succeeded = viewport_clipping_succeeded;
}

void NativeRenderer::clear_race_projection() {
    impl_->race_projection.reset();
    impl_->race_projection_clipping_succeeded = false;
}

void NativeRenderer::replace_race_visibility(NativeVisibilityRuns runs, std::int32_t top,
                                             std::uint16_t mask) {
    impl_->race_visibility = std::move(runs);
    impl_->race_visibility_top = top;
    impl_->race_visibility_mask = mask;
}

void NativeRenderer::clear_race_visibility() { impl_->race_visibility.reset(); }

void NativeRenderer::replace_race_ground_shadow(std::vector<NativeProjectedVertex> polygon,
                                                NativeVisibilityRuns runs, std::int32_t top,
                                                std::uint16_t mask,
                                                std::optional<std::uint16_t> flat_color) {
    impl_->ground_shadow_flat_color = flat_color;
    impl_->ground_shadow_polygon = std::move(polygon);
    impl_->ground_shadow_runs = std::move(runs);
    impl_->ground_shadow_top = top;
    impl_->ground_shadow_mask = mask;
}

void NativeRenderer::clear_race_ground_shadow() {
    impl_->ground_shadow_runs.reset();
    impl_->ground_shadow_polygon.clear();
}

void NativeRenderer::set_race_smoke_noise_table(
    std::span<const std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth> noise_table) {
    std::copy(noise_table.begin(), noise_table.end(), impl_->race_smoke_noise_table.begin());
}

void NativeRenderer::replace_race_smoke_ribbons(std::vector<NativeSmokeRibbonQuad> quads) {
    impl_->race_smoke_ribbons = std::move(quads);
}

void NativeRenderer::replace_race_sorted_smoke(std::vector<NativeSortedSmoke> smoke) {
    impl_->race_sorted_smoke = std::move(smoke);
}

void NativeRenderer::replace_race_ghost(NativeRaceGhost ghost) {
    impl_->race_ghost = std::move(ghost);
}

void NativeRenderer::replace_race_weapon_meshes(std::vector<NativeRaceWeaponMesh> meshes) {
    impl_->race_weapon_meshes = std::move(meshes);
}

void NativeRenderer::replace_race_debris(std::vector<NativeRaceDebris> pieces) {
    impl_->race_debris = std::move(pieces);
}

void NativeRenderer::replace_race_effect_sprites(std::vector<NativeRaceEffectSprite> sprites) {
    impl_->race_effect_sprites = std::move(sprites);
}

void NativeRenderer::replace_race_weapon_quads(std::vector<NativeRaceWeaponQuad> quads) {
    impl_->race_weapon_quads = std::move(quads);
}

void NativeRenderer::clear_race_ghost() { impl_->race_ghost.reset(); }

void NativeRenderer::clear_race_smoke_ribbons() { impl_->race_smoke_ribbons.clear(); }

void NativeRenderer::replace_scene(const VehicleMesh &mesh, const DiagnosticMaterial &material) {
    impl_->make_current();
    auto replacement = impl_->make_scene(mesh, material);
    impl_->scene.swap(replacement);
    impl_->race_ghost_scene.reset();
    impl_->race_ghost.reset();
    impl_->race_opponents.clear();
    impl_->race_opponent_scenes.clear();
    impl_->race_projection.reset();
    impl_->race_projection_clipping_succeeded = false;
}

void NativeRenderer::replace_race_ghost_scene(const VehicleMesh &mesh,
                                              const DiagnosticMaterial &material) {
    impl_->make_current();
    impl_->race_ghost_scene = impl_->make_scene(mesh, material);
}

void NativeRenderer::replace_race_opponent_scenes(std::span<const NativeRaceOpponentScene> scenes) {
    if (scenes.size() > 8U)
        throw std::invalid_argument("race opponent scene count exceeds the supported roster");
    impl_->make_current();
    std::vector<std::unique_ptr<Impl::GpuScene>> replacements;
    replacements.reserve(scenes.size());
    for (const auto &source : scenes) {
        if (!source.mesh || !source.material)
            throw std::invalid_argument("race opponent scene is missing its model or material");
        replacements.push_back(impl_->make_scene(*source.mesh, *source.material));
    }
    impl_->race_opponent_scenes = std::move(replacements);
    impl_->race_opponents.clear();
}

void NativeRenderer::replace_race_opponents(std::vector<NativeRaceOpponent> opponents) {
    if (opponents.size() > 8U)
        throw std::invalid_argument("race opponent count exceeds the prepared model scenes");
    for (const auto &opponent : opponents) {
        if (opponent.scene_index >= impl_->race_opponent_scenes.size() ||
            opponent.projection.vertices.empty() ||
            (opponent.projection.vertical_samples != 1 &&
             opponent.projection.vertical_samples != 2))
            throw std::invalid_argument("invalid race opponent projection");
    }
    std::stable_sort(opponents.begin(), opponents.end(),
                     [](const auto &a, const auto &b) { return a.scene_depth < b.scene_depth; });
    impl_->race_opponents = std::move(opponents);
}

void NativeRenderer::draw(const OrbitCamera &camera, const NativeFrameOptions &options) {
    impl_->make_current();
    if (impl_->profiling_enabled) ++impl_->profile.draw_frames;
    if (impl_->scene == nullptr) throw std::runtime_error("no GPU vehicle is loaded");
    const auto width = std::max(options.width, 1);
    const auto height = std::max(options.height, 1);
    const auto main_width = options.show_texture_atlas ? std::max(width * 3 / 4, 1) : width;
    auto viewport_x = 0;
    auto viewport_y = 0;
    auto viewport_width = main_width;
    auto viewport_height = height;
    std::optional<NativeRaceViewport> race_viewport_target;
    if (options.race_viewport) {
        const auto &logical = *options.race_viewport;
        if (logical.x < 0 || logical.y < 0 || logical.width <= 0 || logical.world_height <= 0 ||
            logical.status_height < 0 || logical.x + logical.width > 640 ||
            logical.y + logical.world_height > 480 || logical.status_y < 0 ||
            logical.status_y + logical.status_height > 480) {
            throw std::invalid_argument("Championship race viewport is outside 640x480");
        }
        const double scale = std::min(static_cast<double>(width) / 640.0,
                                      static_cast<double>(height) / 480.0);
        const int letterbox_x = (width - static_cast<int>(std::lround(640.0 * scale))) / 2;
        const int letterbox_y = (height - static_cast<int>(std::lround(480.0 * scale))) / 2;
        // Scale endpoints once so adjacent bands share their boundary
        // even when the window size is not a multiple of 640x480.
        const auto scaled = [scale](int edge) {
            return static_cast<int>(std::lround(edge * scale));
        };
        viewport_x = letterbox_x + scaled(logical.x);
        viewport_y = height - letterbox_y - scaled(logical.y + logical.world_height);
        viewport_width = std::max(1, scaled(logical.x + logical.width) - scaled(logical.x));
        viewport_height = std::max(1, scaled(logical.y + logical.world_height) - scaled(logical.y));
        const int strip_bottom = scaled(logical.status_y + logical.status_height);
        race_viewport_target = NativeRaceViewport{
            viewport_x, viewport_y, viewport_width, viewport_height,
            strip_bottom - scaled(logical.status_y), height - letterbox_y - strip_bottom,
            logical.preserve_framebuffer};
    } else if (impl_->background_texture != 0U) {
        const auto raster_aspect = static_cast<double>(impl_->background_width) /
                                   static_cast<double>(impl_->background_height);
        const auto region_aspect = static_cast<double>(main_width) / static_cast<double>(height);
        if (region_aspect > raster_aspect) {
            viewport_width = std::max(
                1, static_cast<int>(std::lround(static_cast<double>(height) * raster_aspect)));
            viewport_x = (main_width - viewport_width) / 2;
        } else {
            viewport_height = std::max(
                1, static_cast<int>(std::lround(static_cast<double>(main_width) / raster_aspect)));
            viewport_y = (height - viewport_height) / 2;
        }
    }
    impl_->last_viewport_x = viewport_x;
    impl_->last_viewport_y = viewport_y;
    impl_->last_viewport_width = viewport_width;
    impl_->last_viewport_height = viewport_height;
    glViewport(0, 0, width, height);
    // Around a race picture the bars are black, like the menus'.
    if (impl_->background_texture != 0U)
        glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
    else
        glClearColor(0.055F, 0.070F, 0.090F, 1.0F);
    if (!options.race_viewport || !options.race_viewport->preserve_framebuffer)
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!options.race_viewport)
        impl_->draw_background(viewport_x, viewport_y, viewport_width, viewport_height);
    if (impl_->background_texture != 0U) glClear(GL_DEPTH_BUFFER_BIT);
    glViewport(viewport_x, viewport_y, viewport_width, viewport_height);
    if (options.backface_culling)
        glEnable(GL_CULL_FACE);
    else
        glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    const auto matrices = camera.matrices(viewport_width, viewport_height);
    const auto mvp = multiply(matrices.projection, matrices.view);
    if (options.race_projection_preview && !impl_->race_projection) {
        throw std::runtime_error(
            "race projection preview was requested without a captured projection");
    }
    impl_->scanline_native_viewport_clipping_succeeded =
        options.race_projection_preview ? impl_->race_projection_clipping_succeeded : false;
    impl_->last_draw_was_scanline =
        (options.native_scanline_preview || options.race_projection_preview) && !options.wireframe;
    if (impl_->last_draw_was_scanline) {
        impl_->draw_scanline_preview(
            mvp, camera, options.race_projection_preview ? &*impl_->race_projection : nullptr,
            impl_->race_projection_clipping_succeeded, viewport_x, viewport_y,
            options.race_projection_preview && impl_->background_texture != 0U
                ? static_cast<int>(impl_->background_width)
                : viewport_width,
            options.race_projection_preview && impl_->background_texture != 0U
                ? options.race_viewport_height.value_or(static_cast<int>(impl_->background_height))
                : viewport_height,
            viewport_width, viewport_height, options.backface_culling,
            options.reverse_scanline_winding, options.show_native_wheels,
            options.picker_vehicle_projection ? &*options.picker_vehicle_projection : nullptr,
            options.race_hud, race_viewport_target ? &*race_viewport_target : nullptr,
            options.race_viewport ? options.race_viewport->world_height : 0,
            NativeRaceViewport::status_source_y,
            options.race_viewport ? options.race_viewport->status_height : 0);
    } else {
        glUseProgram(impl_->mesh_program);
        glUniformMatrix4fv(glGetUniformLocation(impl_->mesh_program, "uMvp"), 1, GL_FALSE,
                           mvp.data());
        glUniform1i(glGetUniformLocation(impl_->mesh_program, "uLighting"),
                    options.wireframe ? 0 : 1);
        glUniform1i(glGetUniformLocation(impl_->mesh_program, "uIndexedTextures"), 0);
        glUniform1i(glGetUniformLocation(impl_->mesh_program, "uPalette"), 1);
        std::array<GLint, 9> texture_masks{};
        std::copy(impl_->scene->texture_masks.begin(), impl_->scene->texture_masks.end(),
                  texture_masks.begin());
        glUniform1iv(glGetUniformLocation(impl_->mesh_program, "uTextureMasks[0]"),
                     static_cast<GLsizei>(texture_masks.size()), texture_masks.data());
        std::array<GLint, 9> texture_palette_bases{};
        std::copy(impl_->scene->texture_palette_bases.begin(),
                  impl_->scene->texture_palette_bases.end(), texture_palette_bases.begin());
        glUniform1iv(glGetUniformLocation(impl_->mesh_program, "uTexturePaletteBases[0]"),
                     static_cast<GLsizei>(texture_palette_bases.size()),
                     texture_palette_bases.data());
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, impl_->scene->indexed_texture_array);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, impl_->scene->palette_texture);
        if (options.wireframe) {
            glBindVertexArray(impl_->scene->wire_vao);
            impl_->draw_elements(GL_LINES, impl_->scene->wire_count, GL_UNSIGNED_INT, nullptr);
        } else {
            glBindVertexArray(impl_->scene->solid_vao);
            impl_->draw_elements(GL_TRIANGLES, impl_->scene->solid_count, GL_UNSIGNED_INT, nullptr);
            if (options.show_native_wheels && impl_->scene->wheel_count > 0) {
                glBindVertexArray(impl_->scene->wheel_vao);
                impl_->draw_elements(GL_TRIANGLES, impl_->scene->wheel_count, GL_UNSIGNED_INT,
                                     nullptr);
            }
        }
        glBindVertexArray(0);
        glUseProgram(0);
    }
    if (options.show_texture_atlas) {
        glViewport(0, 0, width, height);
        impl_->draw_atlas(width, height, options.grayscale_texture_indices);
    }
    const auto error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error("OpenGL draw failed with error " + std::to_string(error));
}

void NativeRenderer::present() {
    impl_->make_current();
    if (!impl_->profiling_enabled) {
        SDL_GL_SwapWindow(impl_->window);
        return;
    }
    const auto swap_start = std::chrono::steady_clock::now();
    SDL_GL_SwapWindow(impl_->window);
    impl_->profile.present_swap_nanoseconds += Impl::elapsed_nanoseconds(swap_start);
    ++impl_->profile.present_calls;
    impl_->collect_gpu_draw_queries();
}

void NativeRenderer::set_render_profiling_enabled(bool enabled) {
    impl_->set_profiling_enabled(enabled);
}

NativeRenderProfile NativeRenderer::render_profile() {
    if (impl_->profiling_enabled) {
        impl_->make_current();
        impl_->collect_gpu_draw_queries();
    }
    auto result = impl_->profile;
    for (const auto &query : impl_->gpu_draw_queries) {
        if (query.pending) ++result.gpu_draw_call_samples_pending;
    }
    return result;
}

std::vector<std::uint8_t> NativeRenderer::read_rgba(int &width, int &height) {
    impl_->make_current();
    if (!SDL_GetWindowSizeInPixels(impl_->window, &width, &height))
        Impl::sdl_error("could not query drawable size");
    width = std::max(width, 1);
    height = std::max(height, 1);
    std::vector<std::uint8_t> result(static_cast<std::size_t>(width) * height * 4U);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL back-buffer read failed");
    const auto row_bytes = static_cast<std::size_t>(width) * 4U;
    for (int row = 0; row < height / 2; ++row) {
        const auto top = static_cast<std::size_t>(row) * row_bytes;
        const auto bottom = static_cast<std::size_t>(height - row - 1) * row_bytes;
        for (std::size_t column = 0; column < row_bytes; ++column)
            std::swap(result[top + column], result[bottom + column]);
    }
    return result;
}

std::size_t NativeRenderer::read_geometry_coverage_pixels(int width, int height) {
    impl_->make_current();
    if (impl_->last_draw_was_scanline) return impl_->scanline_geometry_pixels;
    const auto main_width = std::clamp(width * 3 / 4, 1, std::max(width, 1));
    const auto safe_height = std::max(height, 1);
    std::vector<float> depth(static_cast<std::size_t>(main_width) * safe_height, 1.0F);
    glReadPixels(0, 0, main_width, safe_height, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL depth read failed");
    return static_cast<std::size_t>(
        std::count_if(depth.begin(), depth.end(), [](float value) { return value < 0.99999F; }));
}

std::size_t NativeRenderer::read_visible_geometry_span_count(int width, int height) {
    impl_->make_current();
    if (impl_->last_draw_was_scanline) {
        return impl_->scanline_visible_geometry_spans;
    }
    return read_geometry_coverage_pixels(width, height) == 0U ? 0U : 1U;
}

bool NativeRenderer::native_viewport_clipping_succeeded() const noexcept {
    return impl_ != nullptr && impl_->scanline_native_viewport_clipping_succeeded;
}

} // namespace mcr::render

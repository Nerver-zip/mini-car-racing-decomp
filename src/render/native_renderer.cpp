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

void NativeRenderer::replace_race_ground_shadow(NativeRaceShadow shadow) {
    impl_->ground_shadow = std::move(shadow);
}

void NativeRenderer::clear_race_ground_shadow() { impl_->ground_shadow.reset(); }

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
    // FUN_00424610 takes the right run on equal signed depth (0x424708,
    // 0x424825). Reverse submission before the stable scene sort so that
    // two overlapping fragments with equal keys resolve in that order.
    std::reverse(pieces.begin(), pieces.end());
    impl_->race_debris = std::move(pieces);
}

void NativeRenderer::replace_race_effect_sprites(std::vector<NativeRaceEffectSprite> sprites) {
    impl_->race_effect_sprites = std::move(sprites);
}

void NativeRenderer::replace_race_tracers(std::vector<NativeRaceTracer> lines) {
    impl_->race_tracers = std::move(lines);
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
    impl_->race_opponent_shadows.clear();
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
    impl_->race_opponent_shadows.clear();
}

void NativeRenderer::replace_race_opponents(std::vector<NativeRaceOpponent> opponents,
                                            std::vector<NativeRaceShadow> shadows) {
    if (opponents.size() > 8U || shadows.size() > 8U)
        throw std::invalid_argument("race opponent count exceeds the prepared model scenes");
    for (const auto &opponent : opponents) {
        if (opponent.scene_index >= impl_->race_opponent_scenes.size() ||
            opponent.projection.vertices.empty() ||
            !(opponent.projection.samples ==
              SampleGrid::for_level(
                  static_cast<std::uint32_t>(opponent.projection.samples.level()))))
            throw std::invalid_argument("invalid race opponent projection");
    }
    std::stable_sort(opponents.begin(), opponents.end(),
                     [](const auto &a, const auto &b) { return a.scene_depth < b.scene_depth; });
    impl_->race_opponents = std::move(opponents);
    impl_->race_opponent_shadows = std::move(shadows);
}

void NativeRenderer::draw(const OrbitCamera &camera, const NativeFrameOptions &options) {
    impl_->make_current();
    if (impl_->profiling_enabled) ++impl_->profile.draw_frames;
    if (impl_->scene == nullptr) throw std::runtime_error("no GPU vehicle is loaded");
    const auto width = std::max(options.width, 1);
    const auto height = std::max(options.height, 1);
    const auto main_width = options.show_texture_atlas ? std::max(width * 3 / 4, 1) : width;
    const bool scanline =
        (options.native_scanline_preview || options.race_projection_preview) && !options.wireframe;
    auto viewport_x = 0;
    auto viewport_y = 0;
    auto viewport_width = main_width;
    auto viewport_height = height;
    // A race or car-picker picture has a fixed size: compose it there and scale
    // it once when it reaches the window. The other views follow the window.
    const bool fixed_picture =
        scanline && (options.race_projection_preview || options.picker_vehicle_projection);
    if (impl_->background_texture != 0U && fixed_picture && !options.show_texture_atlas) {
        impl_->begin_picture({static_cast<int>(impl_->background_width),
                              static_cast<int>(impl_->background_height)});
        viewport_width = impl_->last_viewport_width;
        viewport_height = impl_->last_viewport_height;
    } else {
        impl_->leave_picture();
        if (impl_->background_texture != 0U) {
            const auto view = place_picture({static_cast<int>(impl_->background_width),
                                             static_cast<int>(impl_->background_height)},
                                            {main_width, height}, impl_->output_policy.scale);
            viewport_x = view.x;
            viewport_y = height - view.y - view.height;
            viewport_width = view.width;
            viewport_height = view.height;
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
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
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
    impl_->last_draw_was_scanline = scanline;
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
            options.race_hud, options.race_viewport ? &*options.race_viewport : nullptr);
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
    impl_->place_picture_on_window();
    // The swap leaves the back buffer undefined; a repeated present or a
    // later read places the picture again.
    impl_->picture_on_window = false;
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

namespace {

// The bound framebuffer, top row first.
std::vector<std::uint8_t> read_bound_rgba(Extent size, GLenum buffer) {
    std::vector<std::uint8_t> result(static_cast<std::size_t>(size.width) * size.height * 4U);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(buffer);
    glReadPixels(0, 0, size.width, size.height, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL frame read failed");
    const auto row_bytes = static_cast<std::size_t>(size.width) * 4U;
    for (int row = 0; row < size.height / 2; ++row) {
        const auto top = static_cast<std::ptrdiff_t>(row) * static_cast<std::ptrdiff_t>(row_bytes);
        const auto bottom = static_cast<std::ptrdiff_t>(size.height - row - 1) *
                            static_cast<std::ptrdiff_t>(row_bytes);
        std::swap_ranges(result.begin() + top,
                         result.begin() + top + static_cast<std::ptrdiff_t>(row_bytes),
                         result.begin() + bottom);
    }
    return result;
}

} // namespace

std::vector<std::uint8_t> NativeRenderer::read_rgba(int &width, int &height) {
    impl_->make_current();
    impl_->place_picture_on_window();
    if (!SDL_GetWindowSizeInPixels(impl_->window, &width, &height))
        Impl::sdl_error("could not query drawable size");
    width = std::max(width, 1);
    height = std::max(height, 1);
    if (impl_->picture_framebuffer != 0U) glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return read_bound_rgba({width, height}, GL_BACK);
}

std::vector<std::uint8_t> NativeRenderer::read_picture_rgba(int &width, int &height) {
    if (!impl_->picture_active) return read_rgba(width, height);
    impl_->make_current();
    glBindFramebuffer(GL_FRAMEBUFFER, impl_->picture_framebuffer);
    width = impl_->picture.internal.width;
    height = impl_->picture.internal.height;
    auto pixels = read_bound_rgba(impl_->picture.internal, GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return pixels;
}

Presentation NativeRenderer::presentation() const noexcept { return impl_->picture; }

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

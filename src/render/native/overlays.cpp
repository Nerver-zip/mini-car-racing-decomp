#include "renderer_impl.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace mcr::render {

void NativeRenderer::Impl::begin_picture(Extent logical) {
    Extent output;
    if (!SDL_GetWindowSizeInPixels(window, &output.width, &output.height))
        sdl_error("could not query drawable size");
    picture = present_picture(logical, internal_override, output, output_policy.scale);
    if (picture_framebuffer == 0U) glGenFramebuffers(1, &picture_framebuffer);
    if (picture_texture == 0U) {
        glGenTextures(1, &picture_texture);
        glBindTexture(GL_TEXTURE_2D, picture_texture);
        const GLint filter = output_policy.sampling == Sampling::linear ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (picture_framebuffer == 0U || picture_texture == 0U)
        throw std::runtime_error("OpenGL race picture allocation failed");
    glBindFramebuffer(GL_FRAMEBUFFER, picture_framebuffer);
    if (picture_size != picture.internal) {
        glBindTexture(GL_TEXTURE_2D, picture_texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, picture.internal.width, picture.internal.height,
                     0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               picture_texture, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            throw std::runtime_error("OpenGL race picture is incomplete");
        }
        picture_size = picture.internal;
    }
    picture_active = true;
    picture_on_window = false;
    last_viewport_x = last_viewport_y = 0;
    last_viewport_width = picture.internal.width;
    last_viewport_height = picture.internal.height;
    glViewport(0, 0, last_viewport_width, last_viewport_height);
    glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);
}

void NativeRenderer::Impl::bind_picture() noexcept {
    if (!picture_active) return;
    glBindFramebuffer(GL_FRAMEBUFFER, picture_framebuffer);
    picture_on_window = false;
}

void NativeRenderer::Impl::leave_picture() noexcept {
    if (picture_framebuffer != 0U) glBindFramebuffer(GL_FRAMEBUFFER, 0);
    picture_active = false;
}

void NativeRenderer::Impl::place_picture_on_window() {
    if (!picture_active || picture_on_window) return;
    // The window may have changed since the picture was composed.
    Extent output;
    if (!SDL_GetWindowSizeInPixels(window, &output.width, &output.height))
        sdl_error("could not query drawable size");
    picture.output = place_picture(picture.logical, output, output_policy.scale);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    picture_on_window = true;
    if (picture.output.empty()) return; // minimized
    glViewport(0, 0, output.width, output.height);
    glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // GL counts rows from the bottom.
    glViewport(picture.output.x, output.height - picture.output.y - picture.output.height,
               picture.output.width, picture.output.height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glUseProgram(scanline_frame_program);
    glUniform1i(glGetUniformLocation(scanline_frame_program, "uFrame"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture_texture);
    glBindVertexArray(texture_vao);
    constexpr std::array<TextureVertex, 4> quad{{
        {{-1.0F, -1.0F}, {0.0F, 0.0F}},
        {{1.0F, -1.0F}, {1.0F, 0.0F}},
        {{1.0F, 1.0F}, {1.0F, 1.0F}},
        {{-1.0F, 1.0F}, {0.0F, 1.0F}},
    }};
    glBindBuffer(GL_ARRAY_BUFFER, texture_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    static_cast<GLsizeiptr>(quad.size() * sizeof(TextureVertex)), quad.data());
    draw_elements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void NativeRenderer::Impl::draw_background(int x, int y, int width, int height) {
    if (background_texture == 0U) return;
    glUseProgram(scanline_frame_program);
    glUniform1i(glGetUniformLocation(scanline_frame_program, "uFrame"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, background_texture);
    glViewport(x, y, width, height);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glBindVertexArray(texture_vao);
    // Input rows are top-to-bottom; texture row zero is addressed by v=0.
    constexpr std::array<TextureVertex, 4> quad{{
        {{-1.0F, -1.0F}, {0.0F, 1.0F}},
        {{1.0F, -1.0F}, {1.0F, 1.0F}},
        {{1.0F, 1.0F}, {1.0F, 0.0F}},
        {{-1.0F, 1.0F}, {0.0F, 0.0F}},
    }};
    glBindBuffer(GL_ARRAY_BUFFER, texture_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    static_cast<GLsizeiptr>(quad.size() * sizeof(TextureVertex)), quad.data());
    draw_elements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void NativeRenderer::Impl::draw_atlas(int width, int height, bool grayscale) {
    if (scene == nullptr || scene->index_textures.empty()) return;
    const int panel_x = width * 3 / 4;
    const int panel_width = width - panel_x;
    glEnable(GL_SCISSOR_TEST);
    glScissor(panel_x, 0, panel_width, height);
    glClearColor(0.095F, 0.112F, 0.135F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    glUseProgram(texture_program);
    glUniform1i(glGetUniformLocation(texture_program, "uIndices"), 0);
    glUniform1i(glGetUniformLocation(texture_program, "uPalette"), 1);
    glUniform1i(glGetUniformLocation(texture_program, "uGrayscale"), grayscale ? 1 : 0);
    glUniform1i(glGetUniformLocation(texture_program, "uPaletteLevel"), 31);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, scene->palette_texture);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(texture_vao);

    const auto count = scene->index_textures.size();
    const auto columns = count > 4U ? 2U : 1U;
    const auto rows = (count + columns - 1U) / columns;
    const float cell_width = static_cast<float>(panel_width) / static_cast<float>(columns);
    const float cell_height = static_cast<float>(height) / static_cast<float>(rows);
    for (std::size_t i = 0; i < count; ++i) {
        glUniform1i(glGetUniformLocation(texture_program, "uPaletteBase"),
                    scene->texture_palette_bases[i]);
        const auto column = i % columns;
        const auto row = i / columns;
        const float margin = 8.0F;
        const float available_width = std::max(cell_width - margin * 2.0F, 1.0F);
        const float available_height = std::max(cell_height - margin * 2.0F, 1.0F);
        const auto size = scene->texture_sizes[i];
        const float texture_ratio = static_cast<float>(size[0]) / size[1];
        const float tile_width = std::min(available_width, available_height * texture_ratio);
        const float tile_height = tile_width / texture_ratio;
        const float center_x = panel_x + (static_cast<float>(column) + 0.5F) * cell_width;
        const float center_y = height - (static_cast<float>(row) + 0.5F) * cell_height;
        const float x0 = center_x - tile_width * 0.5F;
        const float x1 = center_x + tile_width * 0.5F;
        const float y0 = center_y - tile_height * 0.5F;
        const float y1 = center_y + tile_height * 0.5F;
        const auto to_x = [width](float x) { return 2.0F * x / width - 1.0F; };
        const auto to_y = [height](float y) { return 1.0F - 2.0F * y / height; };
        const std::array<TextureVertex, 4> quad{{
            {{to_x(x0), to_y(y1)}, {0.0F, 0.0F}},
            {{to_x(x1), to_y(y1)}, {1.0F, 0.0F}},
            {{to_x(x1), to_y(y0)}, {1.0F, 1.0F}},
            {{to_x(x0), to_y(y0)}, {0.0F, 1.0F}},
        }};
        glBindTexture(GL_TEXTURE_2D, scene->index_textures[i]);
        glBindBuffer(GL_ARRAY_BUFFER, texture_vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        static_cast<GLsizeiptr>(quad.size() * sizeof(TextureVertex)), quad.data());
        draw_elements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

void NativeRenderer::replace_background_rgb565(std::size_t width, std::size_t height,
                                               std::span<const std::uint16_t> pixels) {
    if (width == 0U || height == 0U ||
        width > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        height > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        width > std::numeric_limits<std::size_t>::max() / height ||
        pixels.size() != width * height) {
        throw std::invalid_argument("RGB565 background dimensions do not match its pixels");
    }
    impl_->make_current();
    GLint maximum_texture_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum_texture_size);
    if (maximum_texture_size <= 0 || width > static_cast<std::size_t>(maximum_texture_size) ||
        height > static_cast<std::size_t>(maximum_texture_size)) {
        throw std::invalid_argument("RGB565 background exceeds the OpenGL texture limit");
    }

    const bool allocate_texture = impl_->background_texture == 0U;
    GLuint target_texture = impl_->background_texture;
    if (allocate_texture) {
        glGenTextures(1, &target_texture);
        if (target_texture == 0U)
            throw std::runtime_error("OpenGL background texture allocation failed");
    }
    glBindTexture(GL_TEXTURE_2D, target_texture);
    if (allocate_texture) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    if (!allocate_texture && impl_->background_width == width &&
        impl_->background_height == height) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(width),
                        static_cast<GLsizei>(height), GL_RGB, GL_UNSIGNED_SHORT_5_6_5,
                        pixels.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB565, static_cast<GLsizei>(width),
                     static_cast<GLsizei>(height), 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5,
                     pixels.data());
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (const auto error = glGetError(); error != GL_NO_ERROR) {
        if (allocate_texture) glDeleteTextures(1, &target_texture);
        throw std::runtime_error("OpenGL RGB565 background upload failed with error " +
                                 std::to_string(error));
    }

    impl_->background_texture = target_texture;
    impl_->background_width = width;
    impl_->background_height = height;
    impl_->background_pixels.assign(pixels.begin(), pixels.end());
}

void NativeRenderer::clear_background() {
    impl_->make_current();
    if (impl_->background_texture != 0U) glDeleteTextures(1, &impl_->background_texture);
    impl_->background_texture = 0U;
    impl_->background_width = 0U;
    impl_->background_height = 0U;
    impl_->background_pixels.clear();
}

void NativeRenderer::draw_screen_overlay_rgb565(std::size_t width, std::size_t height,
                                                std::span<const std::uint16_t> pixels) {
    draw_screen_overlay_rgb565_alpha(width, height, pixels, 256U);
}

void NativeRenderer::draw_screen_overlay_rgb565_alpha(std::size_t width, std::size_t height,
                                                      std::span<const std::uint16_t> pixels,
                                                      std::uint16_t alpha_0_to_256) {
    if (alpha_0_to_256 > 256U) {
        throw std::invalid_argument("RGB565 screen overlay alpha exceeds 256");
    }
    if (width == 0U || height == 0U ||
        width > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        height > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        width > std::numeric_limits<std::size_t>::max() / height ||
        width * height > std::numeric_limits<std::size_t>::max() / 4U ||
        pixels.size() != width * height) {
        throw std::invalid_argument("RGB565 screen overlay dimensions do not match its pixels");
    }
    if (impl_->background_texture != 0U &&
        (width != impl_->background_width || height != impl_->background_height)) {
        throw std::invalid_argument(
            "RGB565 screen overlay must match the race background dimensions");
    }
    if (impl_->last_viewport_width <= 0 || impl_->last_viewport_height <= 0) {
        throw std::runtime_error("screen overlay requires a rendered viewport");
    }
    impl_->make_current();
    GLint maximum_texture_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum_texture_size);
    if (maximum_texture_size <= 0 || width > static_cast<std::size_t>(maximum_texture_size) ||
        height > static_cast<std::size_t>(maximum_texture_size)) {
        throw std::invalid_argument("RGB565 screen overlay exceeds the OpenGL texture limit");
    }
    std::vector<std::uint8_t> rgba(width * height * 4U, 0U);
    const auto alpha_8 =
        static_cast<std::uint8_t>((static_cast<unsigned>(alpha_0_to_256) * 255U + 128U) / 256U);
    for (std::size_t i = 0U; i < pixels.size(); ++i) {
        const auto pixel = pixels[i];
        if (pixel == 0U) continue;
        const auto red = static_cast<std::uint8_t>((pixel >> 11U) & 0x1fU);
        const auto green = static_cast<std::uint8_t>((pixel >> 5U) & 0x3fU);
        const auto blue = static_cast<std::uint8_t>(pixel & 0x1fU);
        rgba[i * 4U] = static_cast<std::uint8_t>((red << 3U) | (red >> 2U));
        rgba[i * 4U + 1U] = static_cast<std::uint8_t>((green << 2U) | (green >> 4U));
        rgba[i * 4U + 2U] = static_cast<std::uint8_t>((blue << 3U) | (blue >> 2U));
        rgba[i * 4U + 3U] = alpha_8;
    }

    const bool allocate_texture = impl_->screen_overlay_texture == 0U;
    GLuint target_texture = impl_->screen_overlay_texture;
    if (allocate_texture) {
        glGenTextures(1, &target_texture);
        if (target_texture == 0U) {
            throw std::runtime_error("OpenGL screen overlay texture allocation failed");
        }
    }
    glBindTexture(GL_TEXTURE_2D, target_texture);
    if (allocate_texture) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (!allocate_texture && impl_->screen_overlay_width == width &&
        impl_->screen_overlay_height == height) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(width),
                        static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(width),
                     static_cast<GLsizei>(height), 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        impl_->screen_overlay_width = width;
        impl_->screen_overlay_height = height;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    impl_->bind_picture();
    glViewport(impl_->last_viewport_x, impl_->last_viewport_y, impl_->last_viewport_width,
               impl_->last_viewport_height);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(impl_->scanline_frame_program);
    glUniform1i(glGetUniformLocation(impl_->scanline_frame_program, "uFrame"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target_texture);
    glBindVertexArray(impl_->texture_vao);
    constexpr std::array<Impl::TextureVertex, 4U> quad{{
        {{-1.0F, -1.0F}, {0.0F, 1.0F}},
        {{1.0F, -1.0F}, {1.0F, 1.0F}},
        {{1.0F, 1.0F}, {1.0F, 0.0F}},
        {{-1.0F, 1.0F}, {0.0F, 0.0F}},
    }};
    glBindBuffer(GL_ARRAY_BUFFER, impl_->texture_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    static_cast<GLsizeiptr>(quad.size() * sizeof(Impl::TextureVertex)),
                    quad.data());
    impl_->draw_elements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (allocate_texture) impl_->screen_overlay_texture = target_texture;
    if (const auto error = glGetError(); error != GL_NO_ERROR) {
        throw std::runtime_error("OpenGL screen overlay draw failed with error " +
                                 std::to_string(error));
    }
}

void NativeRenderer::begin_letterboxed_frame(std::size_t image_width, std::size_t image_height) {
    constexpr std::size_t limit = 16384U;
    if (image_width == 0U || image_height == 0U || image_width > limit || image_height > limit)
        throw std::invalid_argument("letterboxed frame has no usable size");
    impl_->make_current();
    impl_->begin_picture({static_cast<int>(image_width), static_cast<int>(image_height)});
}

void NativeRenderer::draw_screen_overlay_rgba(std::size_t width, std::size_t height,
                                              std::span<const std::uint8_t> rgba) {
    if (width == 0U || height == 0U ||
        width > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        height > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        width > std::numeric_limits<std::size_t>::max() / height ||
        width * height > std::numeric_limits<std::size_t>::max() / 4U ||
        rgba.size() != width * height * 4U) {
        throw std::invalid_argument("RGBA screen overlay dimensions do not match its pixels");
    }
    if (impl_->background_texture != 0U &&
        (width != impl_->background_width || height != impl_->background_height)) {
        throw std::invalid_argument(
            "RGBA screen overlay must match the race background dimensions");
    }
    if (impl_->last_viewport_width <= 0 || impl_->last_viewport_height <= 0) {
        throw std::runtime_error("screen overlay requires a rendered viewport");
    }
    impl_->make_current();
    GLint maximum_texture_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum_texture_size);
    if (maximum_texture_size <= 0 || width > static_cast<std::size_t>(maximum_texture_size) ||
        height > static_cast<std::size_t>(maximum_texture_size)) {
        throw std::invalid_argument("RGBA screen overlay exceeds the OpenGL texture limit");
    }

    const bool allocate_texture = impl_->screen_overlay_texture == 0U;
    GLuint target_texture = impl_->screen_overlay_texture;
    if (allocate_texture) {
        glGenTextures(1, &target_texture);
        if (target_texture == 0U) {
            throw std::runtime_error("OpenGL screen overlay texture allocation failed");
        }
    }
    glBindTexture(GL_TEXTURE_2D, target_texture);
    if (allocate_texture) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (!allocate_texture && impl_->screen_overlay_width == width &&
        impl_->screen_overlay_height == height) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(width),
                        static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(width),
                     static_cast<GLsizei>(height), 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        impl_->screen_overlay_width = width;
        impl_->screen_overlay_height = height;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    impl_->bind_picture();
    glViewport(impl_->last_viewport_x, impl_->last_viewport_y, impl_->last_viewport_width,
               impl_->last_viewport_height);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(impl_->scanline_frame_program);
    glUniform1i(glGetUniformLocation(impl_->scanline_frame_program, "uFrame"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target_texture);
    glBindVertexArray(impl_->texture_vao);
    constexpr std::array<Impl::TextureVertex, 4U> quad{{
        {{-1.0F, -1.0F}, {0.0F, 1.0F}},
        {{1.0F, -1.0F}, {1.0F, 1.0F}},
        {{1.0F, 1.0F}, {1.0F, 0.0F}},
        {{-1.0F, 1.0F}, {0.0F, 0.0F}},
    }};
    glBindBuffer(GL_ARRAY_BUFFER, impl_->texture_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    static_cast<GLsizeiptr>(quad.size() * sizeof(Impl::TextureVertex)),
                    quad.data());
    impl_->draw_elements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    if (allocate_texture) impl_->screen_overlay_texture = target_texture;
    if (const auto error = glGetError(); error != GL_NO_ERROR) {
        throw std::runtime_error("OpenGL RGBA screen overlay draw failed with error " +
                                 std::to_string(error));
    }
}

} // namespace mcr::render

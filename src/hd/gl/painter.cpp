#include "mcr/hd/painter.hpp"

#include "mcr/hd/art_maker.hpp"
#include "programs.hpp"
#include "shaders.hpp"

#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::hd {
namespace {

enum Filter : int { nearest, bilinear, bicubic, fine, crisp, trilinear };

struct Layout {
    GLint internal;
    GLenum format, type;
    int bytes; // of one pixel, or of one 4x4 block when compressed
};

Layout layout_of(PixelFormat format) {
    switch (format) {
    case PixelFormat::rgba8: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4};
    case PixelFormat::bc7: return {GL_COMPRESSED_RGBA_BPTC_UNORM, 0, 0, 16};
    case PixelFormat::rgb565: return {GL_RGB8, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 2};
    case PixelFormat::rgba4: return {GL_RGBA4, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, 2};
    case PixelFormat::r8: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1};
    case PixelFormat::jpeg: break; // as_texture() comes first
    }
    throw std::invalid_argument("unknown picture format");
}

std::vector<std::byte> unpacked(const ImageData &data) {
    std::vector<std::byte> result;
    auto blocks = data.bytes;
    int width = data.width, height = data.height;
    for (int level = 0; level < data.levels; ++level) {
        const auto size = static_cast<std::size_t>((width + 3) / 4) *
                          static_cast<std::size_t>((height + 3) / 4) * 16U;
        if (size > blocks.size()) throw std::runtime_error("picture data is too short");
        const auto picture = decompress_bc7(blocks.first(size), width, height);
        for (std::size_t i = 0; i < picture.data.size(); ++i) {
            result.push_back(static_cast<std::byte>(std::lround(picture.data[i] * 255)));
            if (i % 3U == 2U) result.push_back(std::byte{255});
        }
        blocks = blocks.subspan(size);
        width = std::max(1, width / 2), height = std::max(1, height / 2);
    }
    return result;
}

} // namespace

Painter::Painter() {
    program_ = make_program(shaders::vertex, shaders::fragment);
    glUseProgram(program_);
    const auto at = [&](const char *name) { return glGetUniformLocation(program_, name); };
    u_view_ = at("uView"), u_mask_rect_ = at("uMaskRect"), u_mode_ = at("uMode");
    u_filter_ = at("uFilter"), u_layer_ = at("uLayer"), u_soft_ = at("uSoft");
    glUniform1i(at("uTex"), 0);
    glUniform1i(at("uMask"), 1);
    glUniform1i(at("uGbufGeom"), 2);
    glUniform1i(at("uGbufAlbedo"), 3);
    const auto block_index = glGetUniformBlockIndex(program_, "LightingBlock");
    if (block_index != GL_INVALID_INDEX) glUniformBlockBinding(program_, block_index, 0U);
    glGenBuffers(1, &light_ubo_);
    const auto off = disabled_lighting_block();
    glBindBuffer(GL_UNIFORM_BUFFER, light_ubo_);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(GpuLightingBlock), &off, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0U, light_ubo_);
    glGenVertexArrays(1, &arrays_);
    glGenBuffers(1, &buffer_);
    glBindVertexArray(arrays_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    const auto attribute = [](GLuint index, GLint size, std::size_t offset) {
        glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                              reinterpret_cast<const void *>(offset));
        glEnableVertexAttribArray(index);
    };
    attribute(0, 2, offsetof(Vertex, pos));
    attribute(1, 2, offsetof(Vertex, uv));
    attribute(2, 4, offsetof(Vertex, color));
    attribute(3, 2, offsetof(Vertex, map));
    attribute(4, 2, offsetof(Vertex, extra));
    attribute(5, 3, offsetof(Vertex, world));
    attribute(6, 3, offsetof(Vertex, normal));
    glBindVertexArray(0);
    glUseProgram(0);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &largest_);
    GLint samples{};
    glGetIntegerv(GL_MAX_SAMPLES, &samples);
    smooth_samples_ = std::clamp<int>(samples, 1, 4);
    // A driver without hardware unpacks blocks again for every pixel drawn.
    const std::string_view device = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    bc7_ = SDL_GL_ExtensionSupported("GL_ARB_texture_compression_bptc") &&
           device.find("llvmpipe") == std::string_view::npos;
    constexpr std::array<std::byte, 4> pixel{std::byte{255}, std::byte{255}, std::byte{255},
                                             std::byte{255}};
    white_ = upload({PixelFormat::rgba8, 1, 1, 1, pixel, false});
    mask_ = white_;
    gbuf_geom_ = white_;
    gbuf_albedo_ = white_;
}

Painter::~Painter() {
    release(white_);
    if (light_ubo_) glDeleteBuffers(1, &light_ubo_);
    glDeleteBuffers(1, &buffer_);
    glDeleteVertexArrays(1, &arrays_);
    glDeleteProgram(program_);
}

Image Painter::upload(const ImageData &data) {
    if (data.format == PixelFormat::bc7 && !bc7_) {
        const auto bytes = unpacked(data);
        return upload({PixelFormat::rgba8, data.width, data.height, data.levels, bytes, data.repeats});
    }
    const auto layout = layout_of(data.format);
    if (data.width <= 0 || data.height <= 0 || data.levels <= 0 || data.width > largest_ ||
        data.height > largest_)
        throw std::runtime_error("picture does not fit the graphics card");
    Image image{0U, data.width, data.height, 0, 0, static_cast<float>(data.width),
                static_cast<float>(data.height), false, false};
    glGenTextures(1, &image.id);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, image.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    std::size_t at = 0;
    int width = data.width, height = data.height;
    for (int level = 0; level < data.levels; ++level) {
        const bool blocks = data.format == PixelFormat::bc7;
        const auto count = blocks ? static_cast<std::size_t>((width + 3) / 4) *
                                        static_cast<std::size_t>((height + 3) / 4)
                                  : static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        const auto size = count * static_cast<std::size_t>(layout.bytes);
        const bool empty = data.bytes.empty();
        if (!empty && at + size > data.bytes.size()) {
            glDeleteTextures(1, &image.id);
            throw std::runtime_error("picture data is too short");
        }
        const auto *bytes = empty ? nullptr : data.bytes.data() + at;
        if (blocks)
            glCompressedTexImage2D(GL_TEXTURE_2D, level, static_cast<GLenum>(layout.internal), width,
                                   height, 0, static_cast<GLsizei>(size), bytes);
        else
            glTexImage2D(GL_TEXTURE_2D, level, layout.internal, width, height, 0, layout.format,
                         layout.type, bytes);
        at += size;
        width = std::max(1, width / 2), height = std::max(1, height / 2);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, data.levels - 1);
    for (const auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
        glTexParameteri(GL_TEXTURE_2D, axis, data.repeats ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    if (data.repeats && data.levels > 1) // car faces are seen at a slant
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0F);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    data.levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // An unknown anisotropy name only means the older sampling.
    for (auto error = glGetError(); error != GL_NO_ERROR; error = glGetError())
        if (error == GL_OUT_OF_MEMORY) {
            release(image);
            throw std::runtime_error("the graphics card has no memory left");
        }
    return image;
}

void Painter::release(Image &image) noexcept {
    if (image.id) glDeleteTextures(1, &image.id);
    image = {};
}

void Painter::resize(Surface &surface, int width, int height, int samples) {
    samples = std::min(samples, smooth_samples_);
    width = std::clamp(width, 1, largest_), height = std::clamp(height, 1, largest_);
    if (surface.image.width == width && surface.image.height == height &&
        surface.samples == samples)
        return;
    flush();
    release(surface);
    surface.samples = samples;
    surface.image = upload({PixelFormat::rgba8, width, height, 1, {}, false});
    surface.image.smooth = true;
    const auto complete = [] {
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("the graphics driver refused an offscreen picture");
    };
    glGenFramebuffers(1, &surface.framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, surface.framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, surface.image.id, 0);
    complete();
    if (samples > 1) {
        glGenFramebuffers(1, &surface.smooth_framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, surface.smooth_framebuffer);
        glGenRenderbuffers(1, &surface.renderbuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, surface.renderbuffer);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                  surface.renderbuffer);
        complete();
    }
}

Painter::Target Painter::target(const Surface &surface) const noexcept {
    return {surface.samples > 1 ? surface.smooth_framebuffer : surface.framebuffer,
            surface.image.width, surface.image.height};
}

void Painter::finish(Surface &surface, int width, int height) {
    flush();
    if (surface.samples <= 1) return;
    const int w = width ? width : surface.image.width, top = surface.image.height;
    const int bottom = height ? top - height : 0;
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, surface.smooth_framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, surface.framebuffer);
    glBlitFramebuffer(0, bottom, w, top, 0, bottom, w, top, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

void Painter::release(Surface &surface) noexcept {
    release(surface.image);
    for (const auto framebuffer : {surface.framebuffer, surface.smooth_framebuffer})
        if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
    if (surface.renderbuffer) glDeleteRenderbuffers(1, &surface.renderbuffer);
    surface = {};
}

void Painter::begin() {
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear_before_.data());
    glUseProgram(program_);
    glBindVertexArray(arrays_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    glDisable(GL_FRAMEBUFFER_SRGB); // on by default with some window systems
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    vertices_.clear();
    mask(nullptr);
    gbuffer(nullptr, nullptr);
    lighting(disabled_lighting_block());
}

void Painter::end() {
    flush();
    glClearColor(clear_before_[0], clear_before_[1], clear_before_[2], clear_before_[3]);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Painter::view(const View &view) {
    flush();
    view_ = view;
    glBindFramebuffer(GL_FRAMEBUFFER, view.target.framebuffer);
    const int bottom = view.target.height - view.y - view.height;
    glViewport(view.x, bottom, view.width, view.height);
    glEnable(GL_SCISSOR_TEST);
    glScissor(view.x, bottom, view.width, view.height);
    glUniform4f(u_view_, static_cast<float>(view.shown.x), static_cast<float>(view.shown.y),
                static_cast<float>(view.shown.width), static_cast<float>(view.shown.height));
    glUniform1f(u_soft_, view.hard ? 0.0F
                                   : static_cast<float>(std::clamp(0.36 / view.scale(), 0.04, 0.3)));
}

void Painter::clear(Color color) {
    flush();
    glClearColor(color[0], color[1], color[2], color[3]);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Painter::mask(const Image *mask) {
    flush();
    mask_ = mask && mask->id ? *mask : white_;
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, mask_.id);
    glActiveTexture(GL_TEXTURE0);
    glUniform4f(u_mask_rect_, mask_.x, mask_.y, mask_.w, mask_.h);
}

void Painter::lighting(const GpuLightingBlock &block) {
    flush();
    glBindBuffer(GL_UNIFORM_BUFFER, light_ubo_);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(GpuLightingBlock), &block);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0U, light_ubo_);
}

void Painter::gbuffer(const Image *geom, const Image *albedo) {
    flush();
    gbuf_geom_ = geom && geom->id ? *geom : white_;
    gbuf_albedo_ = albedo && albedo->id ? *albedo : white_;
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, gbuf_geom_.id);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, gbuf_albedo_.id);
    glActiveTexture(GL_TEXTURE0);
}

int Painter::filter_for(Paint paint, const Image *image) const noexcept {
    if (!image || image->id == white_.id) return nearest;
    if (image->smooth) return bilinear;
    if (paint == Paint::letters && image->enhanced && !view_.hard) return bicubic;
    if (image->enhanced && paint != Paint::letters) return view_.filtered ? fine : trilinear;
    // Unfiltered original art keeps its pixels square.
    if (view_.hard) return view_.filtered && paint == Paint::face ? bicubic : nearest;
    return view_.filtered ? bicubic : crisp;
}

void Painter::draw(Paint paint, const Image *image, std::span<const Vertex> triangles, Layer layer) {
    if (triangles.empty()) return;
    if (layer != Layer::open && mask_.id == white_.id) layer = Layer::open;
    const Batch wanted{paint, image && image->id ? image->id : white_.id, filter_for(paint, image),
                       layer};
    if (!(wanted == batch_)) {
        flush();
        batch_ = wanted;
    }
    vertices_.insert(vertices_.end(), triangles.begin(), triangles.end());
}

void Painter::flush() {
    if (vertices_.empty()) return;
    glUniform1i(u_mode_, static_cast<int>(batch_.paint));
    glUniform1i(u_filter_, batch_.filter);
    glUniform1i(u_layer_, static_cast<int>(batch_.layer));
    glBindTexture(GL_TEXTURE_2D, batch_.texture);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(Vertex)),
                 vertices_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
    vertices_.clear();
}

Vertex Painter::corner(Point at, float u, float v, Color c, float extra0, float extra1) const noexcept {
    return {{static_cast<float>(at[0]), static_cast<float>(at[1])},
            {u, v},
            {c[0], c[1], c[2], c[3]},
            {static_cast<float>(at[0]), static_cast<float>(at[1])},
            {extra0, extra1}};
}

void Painter::quad(Paint paint, const Image *image, const std::array<Vertex, 4> &c, Layer layer) {
    const std::array triangles{c[0], c[1], c[2], c[0], c[2], c[3]};
    draw(paint, image, triangles, layer);
}

void Painter::rectangle(Paint paint, const Image *image, Box to, Color color, Layer layer,
                        Box source) {
    const auto u0 = static_cast<float>(source.x), v0 = static_cast<float>(source.y);
    const auto u1 = static_cast<float>(source.x + source.width);
    const auto v1 = static_cast<float>(source.y + source.height);
    quad(paint, image,
         {corner({to.x, to.y}, u0, v0, color), corner({to.x + to.width, to.y}, u1, v0, color),
          corner({to.x + to.width, to.y + to.height}, u1, v1, color),
          corner({to.x, to.y + to.height}, u0, v1, color)},
         layer);
}

void Painter::modulate(Box area, std::array<float, 3> factor, std::array<float, 3> add) {
    flush();
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    rectangle(Paint::plain, nullptr, area, {factor[0], factor[1], factor[2], 1});
    flush();
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (add[0] > 0 || add[1] > 0 || add[2] > 0)
        rectangle(Paint::plain, nullptr, area, {add[0], add[1], add[2], 0});
}

} // namespace mcr::hd

#include "renderer_impl.hpp"

#include "mcr/platform/sdl_hints.hpp"
#include "mcr/render/native_gl_config.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace mcr::render {

namespace {

[[nodiscard]] std::string shader_log(GLuint shader) {
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    if (length <= 1) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    GLsizei written = 0;
    glGetShaderInfoLog(shader, length, &written, result.data());
    result.resize(static_cast<std::size_t>(std::max<GLsizei>(written, 0)));
    return result;
}

[[nodiscard]] std::string program_log(GLuint program) {
    GLint length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    if (length <= 1) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    GLsizei written = 0;
    glGetProgramInfoLog(program, length, &written, result.data());
    result.resize(static_cast<std::size_t>(std::max<GLsizei>(written, 0)));
    return result;
}

[[nodiscard]] GLuint compile_shader(GLenum type, const char *source) {
    const auto shader = glCreateShader(type);
    if (shader == 0U) throw std::runtime_error("OpenGL shader allocation failed");
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint status = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        const auto log = shader_log(shader);
        glDeleteShader(shader);
        throw std::runtime_error("OpenGL shader compilation failed: " + log);
    }
    return shader;
}

[[nodiscard]] GLuint make_program(const char *vertex_source, const char *fragment_source) {
    const auto vertex = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment = 0;
    GLuint program = 0;
    try {
        fragment = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
        program = glCreateProgram();
        if (program == 0U) throw std::runtime_error("OpenGL program allocation failed");
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);
        GLint status = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &status);
        if (status != GL_TRUE) {
            throw std::runtime_error("OpenGL shader link failed: " + program_log(program));
        }
    } catch (...) {
        if (program != 0U) glDeleteProgram(program);
        if (fragment != 0U) glDeleteShader(fragment);
        glDeleteShader(vertex);
        throw;
    }
    glDetachShader(program, vertex);
    glDetachShader(program, fragment);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    return program;
}

constexpr const char *mesh_vertex_shader = R"glsl(
#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aColor;
layout(location = 2) in vec3 aNormal;
layout(location = 3) in vec2 aTexelCoordinate;
layout(location = 4) in int aTextureLayer;
layout(location = 5) in int aShadeLevel;
uniform mat4 uMvp;
uniform int uLighting;
out vec3 vColor;
out vec3 vNormal;
noperspective out vec2 vTexelCoordinate;
flat out int vTextureLayer;
flat out int vShadeLevel;
flat out int vLighting;
void main() {
    gl_Position = uMvp * vec4(aPosition, 1.0);
    vColor = aColor;
    vNormal = aNormal;
    vTexelCoordinate = aTexelCoordinate;
    vTextureLayer = aTextureLayer;
    vShadeLevel = aShadeLevel;
    vLighting = uLighting;
}
)glsl";

constexpr const char *mesh_fragment_shader = R"glsl(
#version 330 core
in vec3 vColor;
noperspective in vec2 vTexelCoordinate;
flat in int vTextureLayer;
flat in int vShadeLevel;
uniform sampler2DArray uIndexedTextures;
uniform sampler2D uPalette;
uniform int uTextureMasks[9];
uniform int uTexturePaletteBases[9];
out vec4 outColor;
void main() {
    if (vTextureLayer >= 0) {
        int uCoordinate = int(floor(vTexelCoordinate.x));
        int vCoordinate = int(floor(vTexelCoordinate.y));
        int address = ((vCoordinate & 255) << 6) | (uCoordinate & 63);
        int sampleIndex = address & uTextureMasks[vTextureLayer];
        ivec2 coordinate = ivec2(sampleIndex & 63, sampleIndex >> 6);
        float sampleValue = texelFetch(uIndexedTextures,
            ivec3(coordinate, vTextureLayer), 0).r;
        int paletteIndex = clamp(int(sampleValue * 255.0 + 0.5), 0, 255);
        int level = clamp(vShadeLevel, 0, 31);
        paletteIndex += uTexturePaletteBases[vTextureLayer];
        outColor = vec4(texelFetch(uPalette, ivec2(paletteIndex, level), 0).rgb, 1.0);
        return;
    }
    outColor = vec4(vColor, 1.0);
}
)glsl";

constexpr const char *texture_vertex_shader = R"glsl(
#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexcoord;
out vec2 vTexcoord;
void main() {
    gl_Position = vec4(aPosition, 0.0, 1.0);
    vTexcoord = aTexcoord;
}
)glsl";

constexpr const char *texture_fragment_shader = R"glsl(
#version 330 core
in vec2 vTexcoord;
uniform sampler2D uIndices;
uniform sampler2D uPalette;
uniform int uGrayscale;
uniform int uPaletteLevel;
uniform int uPaletteBase;
out vec4 outColor;
void main() {
    float sampleValue = texture(uIndices, vTexcoord).r;
    if (uGrayscale != 0) {
        outColor = vec4(sampleValue, sampleValue, sampleValue, 1.0);
    } else {
        int paletteIndex = clamp(int(sampleValue * 255.0 + 0.5), 0, 255);
        outColor = vec4(texelFetch(uPalette,
            ivec2(uPaletteBase + paletteIndex, uPaletteLevel), 0).rgb, 1.0);
    }
}
)glsl";

constexpr const char *scanline_frame_fragment_shader = R"glsl(
#version 330 core
in vec2 vTexcoord;
uniform sampler2D uFrame;
out vec4 outColor;
void main() {
    outColor = texture(uFrame, vTexcoord);
}
)glsl";

} // namespace

std::uint64_t
NativeRenderer::Impl::elapsed_nanoseconds(std::chrono::steady_clock::time_point start) noexcept {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now() - start)
                                          .count());
}

void NativeRenderer::Impl::sdl_error(const char *action) {
    throw std::runtime_error(std::string(action) + ": " + SDL_GetError());
}

NativeRenderer::Impl::Impl(const NativeRendererConfig &config)
    : internal_override(config.internal), output_policy(config.output) {
    platform::set_video_hints();
    if (!SDL_Init(SDL_INIT_VIDEO)) sdl_error("SDL video initialization failed");
    try {
        if (!configure_native_gl()) {
            sdl_error("SDL OpenGL attribute setup failed");
        }
        auto flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
        if (config.hidden) flags |= SDL_WINDOW_HIDDEN;
        window = config.window;
        if (window == nullptr) {
            window = SDL_CreateWindow(config.title.c_str(), config.width, config.height, flags);
            owns_window = true;
        }
        if (window == nullptr) sdl_error("SDL window creation failed");
        context = SDL_GL_CreateContext(window);
        if (context == nullptr) sdl_error("OpenGL context creation failed");
        if (!owns_window && std::getenv("MCR_WINDOW_TRACE"))
            std::fprintf(stderr, "window_gl create=%p sdl_id=%u\n", static_cast<void *>(context),
                         SDL_GetWindowID(window));
        if (!SDL_GL_MakeCurrent(window, context)) sdl_error("OpenGL context activation failed");
        if (std::string missing; !gl::load(&missing))
            throw std::runtime_error("OpenGL entry point unavailable: " + missing);
        (void)SDL_GL_SetSwapInterval(1);

        GLint major = 0;
        GLint minor = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        const auto *renderer = glGetString(GL_RENDERER);
        const auto *version = glGetString(GL_VERSION);
        if (renderer == nullptr || version == nullptr || major < 3 || (major == 3 && minor < 3)) {
            throw std::runtime_error("OpenGL 3.3 core is required");
        }
        graphics_info = "OpenGL " + std::to_string(major) + "." + std::to_string(minor) + " / " +
                        reinterpret_cast<const char *>(renderer);

        mesh_program = make_program(mesh_vertex_shader, mesh_fragment_shader);
        texture_program = make_program(texture_vertex_shader, texture_fragment_shader);
        scanline_frame_program =
            make_program(texture_vertex_shader, scanline_frame_fragment_shader);
        glGenVertexArrays(1, &texture_vao);
        glGenBuffers(1, &texture_vbo);
        glGenBuffers(1, &texture_ebo);
        if (texture_vao == 0U || texture_vbo == 0U || texture_ebo == 0U)
            throw std::runtime_error("OpenGL texture preview buffer allocation failed");
        glGenTextures(1, &scanline_frame_texture);
        if (scanline_frame_texture == 0U)
            throw std::runtime_error("OpenGL scanline frame texture allocation failed");
        glBindTexture(GL_TEXTURE_2D, scanline_frame_texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindVertexArray(texture_vao);
        glBindBuffer(GL_ARRAY_BUFFER, texture_vbo);
        glBufferData(GL_ARRAY_BUFFER, 4 * sizeof(TextureVertex), nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, texture_ebo);
        constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
                     indices.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(TextureVertex),
                              reinterpret_cast<void *>(offsetof(TextureVertex, position)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(TextureVertex),
                              reinterpret_cast<void *>(offsetof(TextureVertex, texcoord)));
        glEnableVertexAttribArray(1);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);
        // RGB565 and palette samples are already display-encoded values.
        // Do not apply a linear-to-sRGB transfer when presenting them.
        glDisable(GL_FRAMEBUFFER_SRGB);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_CULL_FACE);
        glClearColor(0.055F, 0.070F, 0.090F, 1.0F);
    } catch (...) {
        cleanup();
        throw;
    }
}

NativeRenderer::Impl::~Impl() { cleanup(); }

void NativeRenderer::Impl::cleanup() noexcept {
    if (context != nullptr && window != nullptr) (void)SDL_GL_MakeCurrent(window, context);
    // Every scene goes before the context: its driver may be unloaded afterwards.
    race_opponent_scenes.clear();
    race_ghost_scene.reset();
    scene.reset();
    std::array<GLuint, gpu_draw_query_capacity> query_ids{};
    GLsizei query_count = 0;
    for (const auto &query : gpu_draw_queries) {
        if (query.id != 0U) query_ids[static_cast<std::size_t>(query_count++)] = query.id;
    }
    if (query_count != 0) glDeleteQueries(query_count, query_ids.data());
    if (texture_ebo != 0U) glDeleteBuffers(1, &texture_ebo);
    if (texture_vbo != 0U) glDeleteBuffers(1, &texture_vbo);
    if (texture_vao != 0U) glDeleteVertexArrays(1, &texture_vao);
    if (scanline_frame_texture != 0U) glDeleteTextures(1, &scanline_frame_texture);
    if (screen_overlay_texture != 0U) glDeleteTextures(1, &screen_overlay_texture);
    if (background_texture != 0U) glDeleteTextures(1, &background_texture);
    if (picture_texture != 0U) glDeleteTextures(1, &picture_texture);
    if (picture_framebuffer != 0U) glDeleteFramebuffers(1, &picture_framebuffer);
    if (scanline_frame_program != 0U) glDeleteProgram(scanline_frame_program);
    if (texture_program != 0U) glDeleteProgram(texture_program);
    if (mesh_program != 0U) glDeleteProgram(mesh_program);
    if (context != nullptr) {
        if (!owns_window && std::getenv("MCR_WINDOW_TRACE"))
            std::fprintf(stderr, "window_gl destroy=%p sdl_id=%u\n", static_cast<void *>(context),
                         SDL_GetWindowID(window));
        SDL_GL_DestroyContext(context);
    }
    context = nullptr;
    if (owns_window && window != nullptr) SDL_DestroyWindow(window);
    window = nullptr;
    // Balance this renderer's video initialization without shutting down
    // other SDL windows and audio owned by an embedding application.
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void NativeRenderer::Impl::make_current() const {
    if (!SDL_GL_MakeCurrent(window, context)) sdl_error("OpenGL context activation failed");
}

void NativeRenderer::Impl::set_profiling_enabled(bool enabled) {
    make_current();
    if (enabled && !profile.gpu_draw_timer_queries_available) {
        std::array<GLuint, gpu_draw_query_capacity> query_ids{};
        glGenQueries(static_cast<GLsizei>(query_ids.size()), query_ids.data());
        for (std::size_t index = 0U; index < query_ids.size(); ++index) {
            gpu_draw_queries[index].id = query_ids[index];
            profile.gpu_draw_timer_queries_available =
                profile.gpu_draw_timer_queries_available || query_ids[index] != 0U;
        }
    }
    profiling_enabled = enabled;
}

void NativeRenderer::Impl::collect_gpu_draw_queries() noexcept {
    for (auto &query : gpu_draw_queries) {
        if (query.id == 0U || !query.pending) continue;
        GLint available = GL_FALSE;
        glGetQueryObjectiv(query.id, GL_QUERY_RESULT_AVAILABLE, &available);
        if (available != GL_TRUE) continue;
        GLuint64 elapsed = 0U;
        glGetQueryObjectui64v(query.id, GL_QUERY_RESULT, &elapsed);
        profile.gpu_draw_call_nanoseconds += static_cast<std::uint64_t>(elapsed);
        ++profile.gpu_draw_call_samples;
        query.pending = false;
    }
}

int NativeRenderer::Impl::begin_gpu_draw_query() noexcept {
    if (!profiling_enabled) return -1;
    for (std::size_t offset = 0U; offset < gpu_draw_queries.size(); ++offset) {
        const auto index = (next_gpu_draw_query + offset) % gpu_draw_queries.size();
        auto &query = gpu_draw_queries[index];
        if (query.id == 0U || query.pending) continue;
        glBeginQuery(GL_TIME_ELAPSED, query.id);
        next_gpu_draw_query = (index + 1U) % gpu_draw_queries.size();
        return static_cast<int>(index);
    }
    ++profile.gpu_draw_call_samples_skipped;
    return -1;
}

void NativeRenderer::Impl::end_gpu_draw_query(int index) noexcept {
    if (index < 0) return;
    glEndQuery(GL_TIME_ELAPSED);
    gpu_draw_queries[static_cast<std::size_t>(index)].pending = true;
}

void NativeRenderer::Impl::draw_elements(GLenum mode, GLsizei count, GLenum type,
                                         const void *indices) noexcept {
    if (!profiling_enabled) {
        glDrawElements(mode, count, type, indices);
        return;
    }
    const auto query = begin_gpu_draw_query();
    const auto start = std::chrono::steady_clock::now();
    glDrawElements(mode, count, type, indices);
    profile.draw_call_cpu_nanoseconds += elapsed_nanoseconds(start);
    ++profile.gpu_draw_calls;
    end_gpu_draw_query(query);
}

} // namespace mcr::render

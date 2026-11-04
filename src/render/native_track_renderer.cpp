#define GL_GLEXT_PROTOTYPES 1
#include <GL/glcorearb.h>

#include "mcr/render/native_track_renderer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace mcr::render {
namespace {

[[noreturn]] void sdl_error(const char* action) {
    throw std::runtime_error(std::string(action) + ": " + SDL_GetError());
}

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

[[nodiscard]] GLuint compile_shader(GLenum type, const char* source) {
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

[[nodiscard]] GLuint make_program(const char* vertex_source,
                                  const char* fragment_source) {
    const auto vertex = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment = 0U;
    GLuint program = 0U;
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

[[nodiscard]] std::array<float, 16> multiply(
    const std::array<float, 16>& a, const std::array<float, 16>& b) noexcept {
    std::array<float, 16> result{};
    for (std::size_t column = 0; column < 4U; ++column) {
        for (std::size_t row = 0; row < 4U; ++row) {
            for (std::size_t k = 0; k < 4U; ++k) {
                result[column * 4U + row] +=
                    a[k * 4U + row] * b[column * 4U + k];
            }
        }
    }
    return result;
}

constexpr const char* vertex_shader = R"glsl(
#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aColor;
layout(location = 2) in vec3 aNormal;
uniform mat4 uMvp;
out vec3 vColor;
out vec3 vNormal;
void main() {
    gl_Position = uMvp * vec4(aPosition, 1.0);
    vColor = aColor;
    vNormal = aNormal;
}
)glsl";

constexpr const char* fragment_shader = R"glsl(
#version 330 core
in vec3 vColor;
in vec3 vNormal;
uniform int uLighting;
out vec4 outColor;
void main() {
    float diffuse = max(dot(normalize(vNormal), normalize(vec3(-0.4, -0.5, 0.8))), 0.0);
    float shade = uLighting != 0 ? (0.34 + 0.66 * diffuse) : 1.0;
    outColor = vec4(vColor * shade, 1.0);
}
)glsl";

struct GpuVertex {
    float position[3]{};
    float color[3]{};
    float normal[3]{};
};

[[nodiscard]] GpuVertex gpu_vertex(const TrackRenderVertex& vertex) noexcept {
    return {{vertex.position[0], vertex.position[1], vertex.position[2]},
            {vertex.color[0], vertex.color[1], vertex.color[2]},
            {vertex.normal[0], vertex.normal[1], vertex.normal[2]}};
}

} // namespace

struct NativeTrackRenderer::Impl {
    struct GpuScene {
        GLuint terrain_vao{};
        GLuint terrain_vbo{};
        GLuint terrain_ebo{};
        GLsizei terrain_index_count{};
        GLuint mesh_vao{};
        GLuint mesh_vbo{};
        GLsizei mesh_vertex_count{};
        GLuint axes_vao{};
        GLuint axes_vbo{};

        ~GpuScene() {
            if (axes_vbo != 0U) glDeleteBuffers(1, &axes_vbo);
            if (axes_vao != 0U) glDeleteVertexArrays(1, &axes_vao);
            if (mesh_vbo != 0U) glDeleteBuffers(1, &mesh_vbo);
            if (mesh_vao != 0U) glDeleteVertexArrays(1, &mesh_vao);
            if (terrain_ebo != 0U) glDeleteBuffers(1, &terrain_ebo);
            if (terrain_vbo != 0U) glDeleteBuffers(1, &terrain_vbo);
            if (terrain_vao != 0U) glDeleteVertexArrays(1, &terrain_vao);
        }
    };

    SDL_Window* window{};
    SDL_GLContext context{};
    GLuint program{};
    bool sdl_initialized{};
    std::string graphics_info;
    std::unique_ptr<GpuScene> scene;

    explicit Impl(const NativeTrackRendererConfig& config) {
        (void)SDL_SetHint(SDL_HINT_OPENGL_FORCE_SRGB_FRAMEBUFFER, "skip");
        if (!SDL_Init(SDL_INIT_VIDEO)) sdl_error("SDL video initialization failed");
        sdl_initialized = true;
        try {
            if (!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) ||
                !SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3) ||
                !SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) ||
                !SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) ||
                !SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24)) {
                sdl_error("SDL OpenGL attribute setup failed");
            }
            auto flags = static_cast<SDL_WindowFlags>(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
            if (config.hidden) flags = static_cast<SDL_WindowFlags>(flags | SDL_WINDOW_HIDDEN);
            window = SDL_CreateWindow(config.title.c_str(), config.width, config.height, flags);
            if (window == nullptr) sdl_error("SDL window creation failed");
            context = SDL_GL_CreateContext(window);
            if (context == nullptr) sdl_error("OpenGL context creation failed");
            if (!SDL_GL_MakeCurrent(window, context))
                sdl_error("OpenGL context activation failed");
            (void)SDL_GL_SetSwapInterval(1);

            GLint major = 0;
            GLint minor = 0;
            glGetIntegerv(GL_MAJOR_VERSION, &major);
            glGetIntegerv(GL_MINOR_VERSION, &minor);
            const auto* renderer = glGetString(GL_RENDERER);
            if (renderer == nullptr || major < 3 || (major == 3 && minor < 3))
                throw std::runtime_error("OpenGL 3.3 core is required");
            graphics_info = "OpenGL " + std::to_string(major) + "." +
                std::to_string(minor) + " / " +
                reinterpret_cast<const char*>(renderer);
            program = make_program(vertex_shader, fragment_shader);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glDisable(GL_CULL_FACE);
            glClearColor(0.055F, 0.070F, 0.090F, 1.0F);
        } catch (...) {
            cleanup();
            throw;
        }
    }

    ~Impl() { cleanup(); }

    void cleanup() noexcept {
        if (context != nullptr && window != nullptr)
            (void)SDL_GL_MakeCurrent(window, context);
        scene.reset();
        if (program != 0U) glDeleteProgram(program);
        program = 0U;
        if (context != nullptr) SDL_GL_DestroyContext(context);
        context = nullptr;
        if (window != nullptr) SDL_DestroyWindow(window);
        window = nullptr;
        if (sdl_initialized) SDL_Quit();
        sdl_initialized = false;
    }

    void make_current() {
        if (!SDL_GL_MakeCurrent(window, context))
            sdl_error("OpenGL context activation failed");
    }

    static void configure_vertex_attributes() {
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offsetof(GpuVertex, position)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offsetof(GpuVertex, color)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offsetof(GpuVertex, normal)));
    }

    [[nodiscard]] std::unique_ptr<GpuScene> make_scene(const TrackWorldMesh& mesh) {
        auto replacement = std::make_unique<GpuScene>();
        std::vector<GpuVertex> terrain;
        terrain.reserve(mesh.terrain_vertices.size());
        for (const auto& vertex : mesh.terrain_vertices) terrain.push_back(gpu_vertex(vertex));
        std::vector<GpuVertex> triangles;
        triangles.reserve(mesh.triangle_vertices.size());
        for (const auto& vertex : mesh.triangle_vertices) triangles.push_back(gpu_vertex(vertex));
        std::array<GpuVertex, 6> axes{};
        std::transform(mesh.world_axes.begin(), mesh.world_axes.end(), axes.begin(), gpu_vertex);
        if (mesh.terrain_indices.size() >
                static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
            triangles.size() >
                static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
            throw std::runtime_error("track geometry exceeds OpenGL draw limits");
        }
        replacement->terrain_index_count =
            static_cast<GLsizei>(mesh.terrain_indices.size());
        replacement->mesh_vertex_count = static_cast<GLsizei>(triangles.size());

        glGenVertexArrays(1, &replacement->terrain_vao);
        glGenBuffers(1, &replacement->terrain_vbo);
        glGenBuffers(1, &replacement->terrain_ebo);
        glBindVertexArray(replacement->terrain_vao);
        glBindBuffer(GL_ARRAY_BUFFER, replacement->terrain_vbo);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(terrain.size() * sizeof(GpuVertex)),
                     terrain.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, replacement->terrain_ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.terrain_indices.size() * sizeof(std::uint32_t)),
                     mesh.terrain_indices.data(), GL_STATIC_DRAW);
        configure_vertex_attributes();

        glGenVertexArrays(1, &replacement->mesh_vao);
        glGenBuffers(1, &replacement->mesh_vbo);
        glBindVertexArray(replacement->mesh_vao);
        glBindBuffer(GL_ARRAY_BUFFER, replacement->mesh_vbo);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(triangles.size() * sizeof(GpuVertex)),
                     triangles.data(), GL_STATIC_DRAW);
        configure_vertex_attributes();

        glGenVertexArrays(1, &replacement->axes_vao);
        glGenBuffers(1, &replacement->axes_vbo);
        glBindVertexArray(replacement->axes_vao);
        glBindBuffer(GL_ARRAY_BUFFER, replacement->axes_vbo);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(axes.size() * sizeof(GpuVertex)),
                     axes.data(), GL_STATIC_DRAW);
        configure_vertex_attributes();
        glBindVertexArray(0);
        return replacement;
    }
};

NativeTrackRenderer::NativeTrackRenderer(const NativeTrackRendererConfig& config)
    : impl_(std::make_unique<Impl>(config)) {}
NativeTrackRenderer::~NativeTrackRenderer() = default;
NativeTrackRenderer::NativeTrackRenderer(NativeTrackRenderer&&) noexcept = default;
NativeTrackRenderer& NativeTrackRenderer::operator=(NativeTrackRenderer&&) noexcept = default;

SDL_Window* NativeTrackRenderer::window() const noexcept {
    return impl_ == nullptr ? nullptr : impl_->window;
}

std::string NativeTrackRenderer::graphics_description() const {
    return impl_ == nullptr ? std::string{} : impl_->graphics_info;
}

void NativeTrackRenderer::replace_scene(const TrackWorldMesh& mesh) {
    impl_->make_current();
    auto replacement = impl_->make_scene(mesh);
    impl_->scene.swap(replacement);
}

void NativeTrackRenderer::draw(const FreeCamera& camera,
                               const NativeTrackFrameOptions& options) {
    impl_->make_current();
    if (impl_->scene == nullptr) throw std::runtime_error("no track geometry is loaded");
    const auto width = std::max(options.width, 1);
    const auto height = std::max(options.height, 1);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glPolygonMode(GL_FRONT_AND_BACK, options.wireframe ? GL_LINE : GL_FILL);
    const auto matrices = camera.matrices(width, height);
    const auto mvp = multiply(matrices.projection, matrices.view);
    glUseProgram(impl_->program);
    glUniformMatrix4fv(glGetUniformLocation(impl_->program, "uMvp"), 1,
                       GL_FALSE, mvp.data());
    if (options.show_heightfield) {
        glUniform1i(glGetUniformLocation(impl_->program, "uLighting"), 1);
        glBindVertexArray(impl_->scene->terrain_vao);
        glDrawElements(GL_TRIANGLES, impl_->scene->terrain_index_count,
                       GL_UNSIGNED_INT, nullptr);
    }
    if (options.show_triangle_mesh) {
        glUniform1i(glGetUniformLocation(impl_->program, "uLighting"), 0);
        glPolygonOffset(-1.0F, -1.0F);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glBindVertexArray(impl_->scene->mesh_vao);
        glDrawArrays(GL_TRIANGLES, 0, impl_->scene->mesh_vertex_count);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    if (options.show_world_axes) {
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glUniform1i(glGetUniformLocation(impl_->program, "uLighting"), 0);
        glBindVertexArray(impl_->scene->axes_vao);
        glDrawArrays(GL_LINES, 0, 6);
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    const auto error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error("OpenGL track draw failed with error " +
                                 std::to_string(error));
}

void NativeTrackRenderer::present() {
    impl_->make_current();
    SDL_GL_SwapWindow(impl_->window);
}

std::vector<std::uint8_t> NativeTrackRenderer::read_rgba(int& width, int& height) {
    impl_->make_current();
    if (!SDL_GetWindowSizeInPixels(impl_->window, &width, &height))
        sdl_error("could not query track window size");
    if (width <= 0 || height <= 0) throw std::runtime_error("track window has invalid size");
    const auto pixel_count = static_cast<std::size_t>(width) *
                             static_cast<std::size_t>(height);
    if (pixel_count > std::numeric_limits<std::size_t>::max() / 4U)
        throw std::runtime_error("track screenshot dimensions overflow address space");
    std::vector<std::uint8_t> pixels(pixel_count * 4U);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    const auto row_bytes = static_cast<std::size_t>(width) * 4U;
    for (int row = 0; row < height / 2; ++row) {
        const auto top = static_cast<std::size_t>(row) * row_bytes;
        const auto bottom = static_cast<std::size_t>(height - 1 - row) * row_bytes;
        for (std::size_t column = 0; column < row_bytes; ++column)
            std::swap(pixels[top + column], pixels[bottom + column]);
    }
    return pixels;
}

} // namespace mcr::render

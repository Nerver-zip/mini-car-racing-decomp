#include "mcr/render/gl_api.hpp"

#include "mcr/render/course_minimap_layout.hpp"
#include "mcr/render/liga_stage_selector.hpp"
#include "mcr/render/native_track_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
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
layout(location = 3) in vec3 aCourseTileColor;
layout(location = 4) in float aCourseTileCoverage;
layout(location = 5) in vec2 aCourseTileUv;
layout(location = 6) in float aCourseTileTextureCoverage;
uniform mat4 uMvp;
out vec3 vColor;
out vec3 vNormal;
out vec3 vCourseTileColor;
out float vCourseTileCoverage;
out vec2 vCourseTileUv;
out float vCourseTileTextureCoverage;
void main() {
    gl_Position = uMvp * vec4(aPosition, 1.0);
    vColor = aColor;
    vNormal = aNormal;
    vCourseTileColor = aCourseTileColor;
    vCourseTileCoverage = aCourseTileCoverage;
    vCourseTileUv = aCourseTileUv;
    vCourseTileTextureCoverage = aCourseTileTextureCoverage;
}
)glsl";

constexpr const char* fragment_shader = R"glsl(
#version 330 core
in vec3 vColor;
in vec3 vNormal;
uniform int uLighting;
uniform int uUseCourseTileColors;
uniform int uUseCourseTileTexture;
uniform int uUseCourseTileCoverage;
uniform sampler2D uCourseTileMap;
uniform sampler2D uCourseTileCoverageMap;
in vec3 vCourseTileColor;
in float vCourseTileCoverage;
in vec2 vCourseTileUv;
in float vCourseTileTextureCoverage;
out vec4 outColor;
void main() {
    float diffuse = max(dot(normalize(vNormal), normalize(vec3(-0.4, -0.5, 0.8))), 0.0);
    float shade = uLighting != 0 ? (0.34 + 0.66 * diffuse) : 1.0;
    vec3 baseColor = vColor;
    if (uUseCourseTileTexture != 0) {
        vec3 tileColor = texture(uCourseTileMap, vCourseTileUv).rgb;
        float tileCoverage = vCourseTileTextureCoverage;
        if (uUseCourseTileCoverage != 0) {
            tileCoverage *= texture(uCourseTileCoverageMap,
                                    vCourseTileUv).r;
        }
        // Missing map cells and terrain beyond the inferred map footprint
        // have no decoded scenery texture; keep diagnostic placeholders out
        // of the 3D environment view.
        const vec3 noTileMapDataColor = vec3(0.16, 0.19, 0.25);
        baseColor = mix(noTileMapDataColor, tileColor,
                        tileCoverage);
    } else if (uUseCourseTileColors != 0) {
        baseColor = mix(vColor, vCourseTileColor, vCourseTileCoverage);
    }
    outColor = vec4(baseColor * shade, 1.0);
}
)glsl";

constexpr const char* raster_vertex_shader = R"glsl(
#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexCoord;
out vec2 vTexCoord;
void main() {
    gl_Position = vec4(aPosition, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)glsl";

constexpr const char* raster_fragment_shader = R"glsl(
#version 330 core
in vec2 vTexCoord;
uniform sampler2D uRaster;
uniform int uShowCameraMarker;
uniform vec2 uCameraMarkerUv;
uniform vec2 uViewportPixels;
out vec4 outColor;
void main() {
    vec3 color = texture(uRaster, vTexCoord).rgb;
    if (uShowCameraMarker != 0) {
        vec2 delta = abs((vTexCoord - uCameraMarkerUv) * uViewportPixels);
        bool halo = (delta.x <= 3.0 && delta.y <= 8.0) ||
                    (delta.y <= 3.0 && delta.x <= 8.0);
        bool cross = (delta.x <= 1.5 && delta.y <= 6.0) ||
                     (delta.y <= 1.5 && delta.x <= 6.0);
        if (halo) color = vec3(0.0, 0.0, 0.0);
        if (cross) color = vec3(0.0, 1.0, 1.0);
        if (delta.x <= 1.5 && delta.y <= 1.5) color = vec3(1.0);
    }
    outColor = vec4(color, 1.0);
}
)glsl";

[[nodiscard]] constexpr std::uint16_t selector_rgb565(
    std::uint8_t red, std::uint8_t green, std::uint8_t blue) noexcept {
    return static_cast<std::uint16_t>(
        ((static_cast<std::uint16_t>(red) >> 3U) << 11U) |
        ((static_cast<std::uint16_t>(green) >> 2U) << 5U) |
        (static_cast<std::uint16_t>(blue) >> 3U));
}

[[nodiscard]] std::array<std::uint8_t, 7U> selector_glyph(char character) noexcept {
    switch (character) {
    case 'A': return {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11};
    case 'B': return {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e};
    case 'C': return {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e};
    case 'D': return {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e};
    case 'E': return {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f};
    case 'F': return {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10};
    case 'G': return {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f};
    case 'I': return {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1f};
    case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f};
    case '1': return {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e};
    case '2': return {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f};
    case '3': return {0x1e, 0x01, 0x01, 0x0e, 0x01, 0x01, 0x1e};
    case '4': return {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02};
    case '5': return {0x1f, 0x10, 0x10, 0x1e, 0x01, 0x01, 0x1e};
    case '-': return {0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00};
    default: return {};
    }
}

void selector_fill_rect(std::vector<std::uint16_t>& pixels, int x, int y,
                        int width, int height, std::uint16_t color) {
    for (int row = std::max(y, 0);
         row < std::min(y + height, liga_stage_selector_art_height); ++row) {
        for (int column = std::max(x, 0);
             column < std::min(x + width, liga_stage_selector_art_width);
             ++column) {
            pixels[static_cast<std::size_t>(row) *
                       liga_stage_selector_art_width +
                   static_cast<std::size_t>(column)] = color;
        }
    }
}

void selector_draw_glyph(std::vector<std::uint16_t>& pixels, char character,
                         int x, int y, std::uint16_t color,
                         int pixel_scale = 2) {
    const auto rows = selector_glyph(character);
    for (std::size_t row = 0U; row < rows.size(); ++row) {
        for (int column = 0; column < 5; ++column) {
            if ((rows[row] & (1U << (4 - column))) == 0U) continue;
            selector_fill_rect(pixels, x + column * pixel_scale,
                               y + static_cast<int>(row) * pixel_scale,
                               pixel_scale, pixel_scale, color);
        }
    }
}

[[nodiscard]] std::vector<std::uint16_t> make_liga_stage_selector_pixels(
    std::size_t selected_resource) {
    constexpr auto background = selector_rgb565(12U, 19U, 29U);
    constexpr auto border = selector_rgb565(68U, 88U, 105U);
    constexpr auto header = selector_rgb565(134U, 163U, 182U);
    constexpr auto button = selector_rgb565(35U, 51U, 66U);
    constexpr auto selected = selector_rgb565(22U, 116U, 111U);
    constexpr auto label = selector_rgb565(225U, 235U, 242U);
    std::vector<std::uint16_t> pixels(
        static_cast<std::size_t>(liga_stage_selector_art_width) *
            liga_stage_selector_art_height,
        background);
    selector_fill_rect(pixels, 0, 0, liga_stage_selector_art_width, 1, border);
    selector_fill_rect(pixels, 0, liga_stage_selector_art_height - 1,
                       liga_stage_selector_art_width, 1, border);
    selector_fill_rect(pixels, 0, 0, 1, liga_stage_selector_art_height, border);
    selector_fill_rect(pixels, liga_stage_selector_art_width - 1, 0, 1,
                       liga_stage_selector_art_height, border);

    constexpr std::array<char, 8U> title{'L', 'I', 'G', 'A', ' ', 'A', '-', 'G'};
    for (std::size_t i = 0U; i < title.size(); ++i) {
        selector_draw_glyph(pixels, title[i], 14 + static_cast<int>(i) * 12,
                            10, label);
    }
    selector_fill_rect(pixels, 12, 30, liga_stage_selector_art_width - 24, 1,
                       border);

    constexpr int button_x = 54;
    constexpr int button_y = 58;
    constexpr int button_width = 34;
    constexpr int button_height = 20;
    constexpr int button_stride_x = 38;
    constexpr int button_stride_y = 25;
    for (std::size_t column = 0U; column < app::stages_per_liga; ++column) {
        const auto x = button_x + static_cast<int>(column) * button_stride_x;
        selector_draw_glyph(pixels, static_cast<char>('1' + column), x + 12, 37,
                            header);
    }
    for (std::size_t row = 0U;
         row < app::confirmed_liga_stage_count / app::stages_per_liga; ++row) {
        const auto y = button_y + static_cast<int>(row) * button_stride_y;
        selector_draw_glyph(pixels, static_cast<char>('A' + row), 20, y + 3,
                            header);
        for (std::size_t column = 0U; column < app::stages_per_liga; ++column) {
            const auto resource = row * app::stages_per_liga + column;
            const auto x = button_x + static_cast<int>(column) * button_stride_x;
            selector_fill_rect(pixels, x, y, button_width, button_height, border);
            selector_fill_rect(pixels, x + 1, y + 1, button_width - 2,
                               button_height - 2,
                               resource == selected_resource ? selected : button);
            selector_draw_glyph(pixels, static_cast<char>('1' + column),
                                x + 12, y + 3, label);
        }
    }
    return pixels;
}

struct GpuVertex {
    float position[3]{};
    float color[3]{};
    float normal[3]{};
    float course_tile_color[3]{};
    float course_tile_coverage{};
    float course_tile_uv[2]{};
    float course_tile_texture_coverage{};
};

[[nodiscard]] GpuVertex gpu_vertex(const TrackRenderVertex& vertex) noexcept {
    return {{vertex.position[0], vertex.position[1], vertex.position[2]},
            {vertex.color[0], vertex.color[1], vertex.color[2]},
            {vertex.normal[0], vertex.normal[1], vertex.normal[2]},
            {vertex.course_tile_color[0], vertex.course_tile_color[1],
             vertex.course_tile_color[2]},
            vertex.course_tile_coverage,
            {vertex.course_tile_uv[0], vertex.course_tile_uv[1]},
            vertex.course_tile_texture_coverage};
}

} // namespace

struct NativeTrackRenderer::Impl {
    struct GpuScene {
        GLuint terrain_vao{};
        GLuint terrain_vbo{};
        GLuint terrain_ebo{};
        GLsizei terrain_index_count{};
        GLuint course_map_vao{};
        GLuint course_map_vbo{};
        GLuint course_map_ebo{};
        GLsizei course_map_index_count{};
        GLuint course_tile_texture{};
        GLuint course_tile_coverage_texture{};
        GLuint mesh_vao{};
        GLuint mesh_vbo{};
        GLsizei mesh_vertex_count{};
        GLuint axes_vao{};
        GLuint axes_vbo{};

        ~GpuScene() {
            if (course_tile_texture != 0U)
                glDeleteTextures(1, &course_tile_texture);
            if (course_tile_coverage_texture != 0U)
                glDeleteTextures(1, &course_tile_coverage_texture);
            if (course_map_ebo != 0U) glDeleteBuffers(1, &course_map_ebo);
            if (course_map_vbo != 0U) glDeleteBuffers(1, &course_map_vbo);
            if (course_map_vao != 0U) glDeleteVertexArrays(1, &course_map_vao);
            if (axes_vbo != 0U) glDeleteBuffers(1, &axes_vbo);
            if (axes_vao != 0U) glDeleteVertexArrays(1, &axes_vao);
            if (mesh_vbo != 0U) glDeleteBuffers(1, &mesh_vbo);
            if (mesh_vao != 0U) glDeleteVertexArrays(1, &mesh_vao);
            if (terrain_ebo != 0U) glDeleteBuffers(1, &terrain_ebo);
            if (terrain_vbo != 0U) glDeleteBuffers(1, &terrain_vbo);
            if (terrain_vao != 0U) glDeleteVertexArrays(1, &terrain_vao);
        }
    };

    struct GpuRaster {
        GLuint vao{};
        GLuint vbo{};
        GLuint texture{};
        GLsizei width{};
        GLsizei height{};

        ~GpuRaster() {
            if (texture != 0U) glDeleteTextures(1, &texture);
            if (vbo != 0U) glDeleteBuffers(1, &vbo);
            if (vao != 0U) glDeleteVertexArrays(1, &vao);
        }
    };

    SDL_Window* window{};
    SDL_GLContext context{};
    GLuint program{};
    GLuint raster_program{};
    bool sdl_initialized{};
    std::string graphics_info;
    std::unique_ptr<GpuScene> scene;
    std::unique_ptr<GpuRaster> course_raster;
    std::unique_ptr<GpuRaster> course_minimap;
    std::unique_ptr<GpuRaster> liga_stage_selector;
    std::optional<std::size_t> liga_stage_selector_resource;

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
            if (std::string missing; !gl::load(&missing))
                throw std::runtime_error("OpenGL entry point unavailable: " + missing);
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
            raster_program = make_program(raster_vertex_shader,
                                          raster_fragment_shader);
            glEnable(GL_DEPTH_TEST);
            // Decoded RGB565 colors already represent display values.
            glDisable(GL_FRAMEBUFFER_SRGB);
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
        course_raster.reset();
        course_minimap.reset();
        liga_stage_selector.reset();
        scene.reset();
        if (raster_program != 0U) glDeleteProgram(raster_program);
        raster_program = 0U;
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
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offsetof(
                                  GpuVertex, course_tile_color)));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offsetof(
                                  GpuVertex, course_tile_coverage)));
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offsetof(
                                  GpuVertex, course_tile_uv)));
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offsetof(
                                  GpuVertex, course_tile_texture_coverage)));
    }

    [[nodiscard]] std::unique_ptr<GpuScene> make_scene(
        const TrackWorldMesh& mesh,
        std::size_t tile_texture_width = 0U,
        std::size_t tile_texture_height = 0U,
        std::span<const std::uint16_t> tile_texture_pixels = {},
        std::size_t tile_map_width = 0U,
        std::size_t tile_map_height = 0U,
        std::span<const std::uint8_t> tile_cell_coverage = {}) {
        auto replacement = std::make_unique<GpuScene>();
        const auto has_tile_cell_coverage =
            tile_map_width != 0U && tile_map_height != 0U;
        if (has_tile_cell_coverage) {
            if (tile_map_width > std::numeric_limits<std::size_t>::max() /
                                     tile_map_height ||
                tile_cell_coverage.size() != tile_map_width * tile_map_height ||
                tile_texture_width == 0U || tile_texture_height == 0U) {
                throw std::runtime_error("course tile coverage storage is invalid");
            }
        } else if (tile_map_width != 0U || tile_map_height != 0U ||
                   !tile_cell_coverage.empty()) {
            throw std::runtime_error("course tile coverage dimensions are invalid");
        }
        if (tile_texture_width == 0U || tile_texture_height == 0U) {
            if (tile_texture_width != 0U || tile_texture_height != 0U ||
                !tile_texture_pixels.empty()) {
                throw std::runtime_error("course tile texture dimensions are invalid");
            }
        } else {
            if (tile_texture_width >
                    std::numeric_limits<std::size_t>::max() /
                        tile_texture_height ||
                tile_texture_pixels.size() !=
                    tile_texture_width * tile_texture_height ||
                tile_texture_width >
                    static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
                tile_texture_height >
                    static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
                throw std::runtime_error("course tile texture storage is invalid");
            }
            GLint maximum_texture_size{};
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum_texture_size);
            if (maximum_texture_size > 0 &&
                tile_texture_width <=
                    static_cast<std::size_t>(maximum_texture_size) &&
                tile_texture_height <=
                    static_cast<std::size_t>(maximum_texture_size)) {
                glGenTextures(1, &replacement->course_tile_texture);
                glBindTexture(GL_TEXTURE_2D,
                              replacement->course_tile_texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                                GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                                GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                                GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                                GL_CLAMP_TO_EDGE);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
                glTexImage2D(
                    GL_TEXTURE_2D, 0, GL_RGB8,
                    static_cast<GLsizei>(tile_texture_width),
                    static_cast<GLsizei>(tile_texture_height), 0, GL_RGB,
                    GL_UNSIGNED_SHORT_5_6_5, tile_texture_pixels.data());
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glBindTexture(GL_TEXTURE_2D, 0);
                const auto texture_error = glGetError();
                if (texture_error != GL_NO_ERROR) {
                    while (glGetError() != GL_NO_ERROR) {}
                    glDeleteTextures(1, &replacement->course_tile_texture);
                    replacement->course_tile_texture = 0U;
                }
            }
            if (has_tile_cell_coverage &&
                replacement->course_tile_texture != 0U &&
                maximum_texture_size > 0 &&
                tile_map_width <=
                    static_cast<std::size_t>(maximum_texture_size) &&
                tile_map_height <=
                    static_cast<std::size_t>(maximum_texture_size)) {
                std::vector<std::uint8_t> normalized_coverage;
                normalized_coverage.reserve(tile_cell_coverage.size());
                for (const auto covered : tile_cell_coverage) {
                    normalized_coverage.push_back(covered == 0U ? 0U : 255U);
                }
                glGenTextures(1, &replacement->course_tile_coverage_texture);
                glBindTexture(GL_TEXTURE_2D,
                              replacement->course_tile_coverage_texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                                GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                                GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                                GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                                GL_CLAMP_TO_EDGE);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexImage2D(
                    GL_TEXTURE_2D, 0, GL_R8,
                    static_cast<GLsizei>(tile_map_width),
                    static_cast<GLsizei>(tile_map_height), 0, GL_RED,
                    GL_UNSIGNED_BYTE, normalized_coverage.data());
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glBindTexture(GL_TEXTURE_2D, 0);
                const auto coverage_error = glGetError();
                if (coverage_error != GL_NO_ERROR) {
                    while (glGetError() != GL_NO_ERROR) {}
                    glDeleteTextures(
                        1, &replacement->course_tile_coverage_texture);
                    replacement->course_tile_coverage_texture = 0U;
                }
            }
            if (has_tile_cell_coverage &&
                replacement->course_tile_coverage_texture == 0U &&
                replacement->course_tile_texture != 0U) {
                glDeleteTextures(1, &replacement->course_tile_texture);
                replacement->course_tile_texture = 0U;
            }
        }
        std::vector<GpuVertex> terrain;
        terrain.reserve(mesh.terrain_vertices.size());
        for (const auto& vertex : mesh.terrain_vertices) terrain.push_back(gpu_vertex(vertex));
        std::vector<GpuVertex> triangles;
        triangles.reserve(mesh.triangle_vertices.size());
        for (const auto& vertex : mesh.triangle_vertices) triangles.push_back(gpu_vertex(vertex));
        std::vector<GpuVertex> course_map;
        course_map.reserve(mesh.course_map_vertices.size());
        for (const auto& vertex : mesh.course_map_vertices)
            course_map.push_back(gpu_vertex(vertex));
        std::array<GpuVertex, 6> axes{};
        std::transform(mesh.world_axes.begin(), mesh.world_axes.end(), axes.begin(), gpu_vertex);
        if (mesh.terrain_indices.size() >
                static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
            triangles.size() >
                static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
            mesh.course_map_indices.size() >
                static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
            (!course_map.empty() && mesh.course_map_indices.empty()) ||
            (course_map.empty() && !mesh.course_map_indices.empty()) ||
            std::any_of(mesh.course_map_indices.begin(),
                        mesh.course_map_indices.end(),
                        [&course_map](std::uint32_t index) {
                            return index >= course_map.size();
                        })) {
            throw std::runtime_error("track geometry exceeds OpenGL draw limits");
        }
        replacement->terrain_index_count =
            static_cast<GLsizei>(mesh.terrain_indices.size());
        replacement->course_map_index_count =
            static_cast<GLsizei>(mesh.course_map_indices.size());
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

        glGenVertexArrays(1, &replacement->course_map_vao);
        glGenBuffers(1, &replacement->course_map_vbo);
        glGenBuffers(1, &replacement->course_map_ebo);
        glBindVertexArray(replacement->course_map_vao);
        glBindBuffer(GL_ARRAY_BUFFER, replacement->course_map_vbo);
        glBufferData(
            GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(course_map.size() * sizeof(GpuVertex)),
            course_map.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, replacement->course_map_ebo);
        glBufferData(
            GL_ELEMENT_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(mesh.course_map_indices.size() *
                                    sizeof(std::uint32_t)),
            mesh.course_map_indices.data(), GL_STATIC_DRAW);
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

    [[nodiscard]] std::unique_ptr<GpuRaster> make_course_raster(
        std::size_t width, std::size_t height,
        std::span<const std::uint16_t> pixels) {
        if (width == 0U || height == 0U ||
            width > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
            height > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
            width > std::numeric_limits<std::size_t>::max() / height ||
            pixels.size() != width * height ||
            width * height > std::numeric_limits<std::size_t>::max() / 3U) {
            throw std::runtime_error("course raster dimensions or storage are invalid");
        }

        std::vector<std::uint8_t> rgb(width * height * 3U);
        for (std::size_t pixel = 0; pixel < pixels.size(); ++pixel) {
            const auto packed = pixels[pixel];
            const auto red = static_cast<std::uint8_t>((packed >> 11U) & 0x1fU);
            const auto green = static_cast<std::uint8_t>((packed >> 5U) & 0x3fU);
            const auto blue = static_cast<std::uint8_t>(packed & 0x1fU);
            rgb[pixel * 3U] = static_cast<std::uint8_t>((red << 3U) | (red >> 2U));
            rgb[pixel * 3U + 1U] =
                static_cast<std::uint8_t>((green << 2U) | (green >> 4U));
            rgb[pixel * 3U + 2U] = static_cast<std::uint8_t>((blue << 3U) | (blue >> 2U));
        }

        auto replacement = std::make_unique<GpuRaster>();
        replacement->width = static_cast<GLsizei>(width);
        replacement->height = static_cast<GLsizei>(height);
        constexpr std::array<float, 16> quad{
            -1.0F, -1.0F, 0.0F, 1.0F,
             1.0F, -1.0F, 1.0F, 1.0F,
            -1.0F,  1.0F, 0.0F, 0.0F,
             1.0F,  1.0F, 1.0F, 0.0F,
        };
        glGenVertexArrays(1, &replacement->vao);
        glGenBuffers(1, &replacement->vbo);
        glBindVertexArray(replacement->vao);
        glBindBuffer(GL_ARRAY_BUFFER, replacement->vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                              reinterpret_cast<const void*>(2U * sizeof(float)));
        glGenTextures(1, &replacement->texture);
        glBindTexture(GL_TEXTURE_2D, replacement->texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8,
                     replacement->width, replacement->height, 0,
                     GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindVertexArray(0);
        return replacement;
    }

    void draw_raster_texture(
        const GpuRaster& raster, bool show_marker,
        std::array<float, 2U> marker_uv, int viewport_width,
        int viewport_height) const {
        glUseProgram(raster_program);
        glUniform1i(glGetUniformLocation(raster_program, "uRaster"), 0);
        glUniform1i(glGetUniformLocation(raster_program, "uShowCameraMarker"),
                    show_marker ? 1 : 0);
        glUniform2f(glGetUniformLocation(raster_program, "uCameraMarkerUv"),
                    marker_uv[0], marker_uv[1]);
        glUniform2f(glGetUniformLocation(raster_program, "uViewportPixels"),
                    static_cast<float>(viewport_width),
                    static_cast<float>(viewport_height));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, raster.texture);
        glBindVertexArray(raster.vao);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glUseProgram(0);
    }

    void draw_liga_stage_selector(std::size_t selected_resource,
                                  int viewport_width,
                                  int viewport_height) {
        const auto layout = liga_stage_selector_layout(viewport_width,
                                                       viewport_height);
        if (layout.width <= 0 || layout.height <= 0) return;
        if (liga_stage_selector == nullptr ||
            liga_stage_selector_resource != selected_resource) {
            const auto pixels =
                make_liga_stage_selector_pixels(selected_resource);
            liga_stage_selector = make_course_raster(
                liga_stage_selector_art_width, liga_stage_selector_art_height,
                pixels);
            liga_stage_selector_resource = selected_resource;
        }
        glDisable(GL_DEPTH_TEST);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glViewport(layout.x,
                   viewport_height - layout.y - layout.height,
                   layout.width, layout.height);
        draw_raster_texture(*liga_stage_selector, false, {}, layout.width,
                            layout.height);
        glViewport(0, 0, viewport_width, viewport_height);
        glEnable(GL_DEPTH_TEST);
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

bool NativeTrackRenderer::replace_scene(
    const TrackWorldMesh& mesh,
    std::size_t tile_texture_width,
    std::size_t tile_texture_height,
    std::span<const std::uint16_t> tile_texture_pixels,
    std::size_t tile_map_width,
    std::size_t tile_map_height,
    std::span<const std::uint8_t> tile_cell_coverage) {
    impl_->make_current();
    auto replacement = impl_->make_scene(
        mesh, tile_texture_width, tile_texture_height, tile_texture_pixels,
        tile_map_width, tile_map_height, tile_cell_coverage);
    const bool texture_uploaded = replacement->course_tile_texture != 0U;
    impl_->scene.swap(replacement);
    return texture_uploaded;
}

void NativeTrackRenderer::replace_course_raster_rgb565(
    std::size_t width, std::size_t height,
    std::span<const std::uint16_t> pixels) {
    impl_->make_current();
    auto replacement = impl_->make_course_raster(width, height, pixels);
    impl_->course_raster.swap(replacement);
}

void NativeTrackRenderer::replace_course_minimap_rgb565(
    std::size_t width, std::size_t height,
    std::span<const std::uint16_t> pixels) {
    impl_->make_current();
    auto replacement = impl_->make_course_raster(width, height, pixels);
    impl_->course_minimap.swap(replacement);
}

void NativeTrackRenderer::draw(const FreeCamera& camera,
                               const NativeTrackFrameOptions& options) {
    impl_->make_current();
    if (impl_->scene == nullptr) throw std::runtime_error("no track geometry is loaded");
    const auto width = std::max(options.width, 1);
    const auto height = std::max(options.height, 1);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (options.show_course_raster) {
        if (impl_->course_raster == nullptr)
            throw std::runtime_error("no course raster is loaded");
        const auto raster_aspect =
            static_cast<double>(impl_->course_raster->width) /
            static_cast<double>(impl_->course_raster->height);
        const auto viewport_aspect = static_cast<double>(width) /
                                     static_cast<double>(height);
        int raster_width = width;
        int raster_height = height;
        if (raster_aspect > viewport_aspect) {
            raster_height = std::max(
                1, static_cast<int>(static_cast<double>(width) / raster_aspect));
        } else {
            raster_width = std::max(
                1, static_cast<int>(static_cast<double>(height) * raster_aspect));
        }
        glViewport((width - raster_width) / 2, (height - raster_height) / 2,
                   raster_width, raster_height);
        glDisable(GL_DEPTH_TEST);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        impl_->draw_raster_texture(*impl_->course_raster, false, {},
                                   raster_width, raster_height);
        glEnable(GL_DEPTH_TEST);
        if (options.show_liga_stage_selector) {
            impl_->draw_liga_stage_selector(options.selected_course_resource,
                                            width, height);
        }
        const auto error = glGetError();
        if (error != GL_NO_ERROR)
            throw std::runtime_error("OpenGL course raster draw failed with error " +
                                     std::to_string(error));
        return;
    }
    glPolygonMode(GL_FRONT_AND_BACK, options.wireframe ? GL_LINE : GL_FILL);
    const auto matrices = camera.matrices(width, height);
    const auto mvp = multiply(matrices.projection, matrices.view);
    glUseProgram(impl_->program);
    glUniformMatrix4fv(glGetUniformLocation(impl_->program, "uMvp"), 1,
                       GL_FALSE, mvp.data());
    if (options.show_course_map_surface &&
        impl_->scene->course_map_index_count > 0) {
        glUniform1i(glGetUniformLocation(impl_->program, "uLighting"), 0);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uUseCourseTileColors"),
                    options.show_course_tile_map_overlay ? 1 : 0);
        const bool use_tile_texture =
            options.show_course_tile_map_overlay &&
            impl_->scene->course_tile_texture != 0U;
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uUseCourseTileTexture"),
                    use_tile_texture ? 1 : 0);
        glUniform1i(glGetUniformLocation(impl_->program, "uCourseTileMap"), 0);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uCourseTileCoverageMap"), 1);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uUseCourseTileCoverage"), 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,
                      use_tile_texture ? impl_->scene->course_tile_texture : 0U);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0U);
        glActiveTexture(GL_TEXTURE0);
        glBindVertexArray(impl_->scene->course_map_vao);
        glDrawElements(GL_TRIANGLES, impl_->scene->course_map_index_count,
                       GL_UNSIGNED_INT, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (options.show_heightfield) {
        glUniform1i(glGetUniformLocation(impl_->program, "uLighting"), 1);
        glUniform1i(glGetUniformLocation(impl_->program, "uUseCourseTileColors"),
                    options.show_course_tile_map_overlay ? 1 : 0);
        const bool use_tile_texture =
            options.show_course_tile_map_overlay &&
            impl_->scene->course_tile_texture != 0U;
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uUseCourseTileTexture"),
                    use_tile_texture ? 1 : 0);
        glUniform1i(glGetUniformLocation(impl_->program, "uCourseTileMap"), 0);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uCourseTileCoverageMap"), 1);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uUseCourseTileCoverage"),
                    use_tile_texture &&
                        impl_->scene->course_tile_coverage_texture != 0U
                        ? 1 : 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,
                      use_tile_texture ? impl_->scene->course_tile_texture : 0U);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,
                      use_tile_texture
                          ? impl_->scene->course_tile_coverage_texture : 0U);
        glActiveTexture(GL_TEXTURE0);
        glBindVertexArray(impl_->scene->terrain_vao);
        glDrawElements(GL_TRIANGLES, impl_->scene->terrain_index_count,
                       GL_UNSIGNED_INT, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    if (options.show_triangle_mesh) {
        glUniform1i(glGetUniformLocation(impl_->program, "uLighting"), 0);
        glUniform1i(glGetUniformLocation(impl_->program, "uUseCourseTileColors"), 0);
        const bool use_course_face_texture =
            options.show_course_face_texture &&
            impl_->scene->course_tile_texture != 0U;
        glUniform1i(glGetUniformLocation(impl_->program, "uUseCourseTileTexture"),
                    use_course_face_texture ? 1 : 0);
        glUniform1i(glGetUniformLocation(impl_->program, "uCourseTileMap"), 0);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uCourseTileCoverageMap"), 1);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uUseCourseTileCoverage"),
                    use_course_face_texture &&
                        impl_->scene->course_tile_coverage_texture != 0U
                        ? 1 : 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,
                      use_course_face_texture
                          ? impl_->scene->course_tile_texture : 0U);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,
                      use_course_face_texture
                          ? impl_->scene->course_tile_coverage_texture : 0U);
        glActiveTexture(GL_TEXTURE0);
        glPolygonOffset(-1.0F, -1.0F);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glBindVertexArray(impl_->scene->mesh_vao);
        glDrawArrays(GL_TRIANGLES, 0, impl_->scene->mesh_vertex_count);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    if (options.show_world_axes) {
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glUniform1i(glGetUniformLocation(impl_->program, "uLighting"), 0);
        glUniform1i(glGetUniformLocation(impl_->program, "uUseCourseTileColors"), 0);
        glUniform1i(glGetUniformLocation(impl_->program, "uUseCourseTileTexture"), 0);
        glUniform1i(glGetUniformLocation(impl_->program,
                                        "uUseCourseTileCoverage"), 0);
        glBindVertexArray(impl_->scene->axes_vao);
        glDrawArrays(GL_LINES, 0, 6);
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    if (options.show_course_minimap && impl_->course_minimap != nullptr) {
        constexpr int border = 3;
        const auto minimap_rect = course_minimap_layout(
            width, height, static_cast<std::size_t>(impl_->course_minimap->width),
            static_cast<std::size_t>(impl_->course_minimap->height));
        if (minimap_rect) {
            const auto minimap_x = minimap_rect->x;
            const auto minimap_y =
                height - minimap_rect->y - minimap_rect->height;

            GLfloat clear_color[4]{};
            glGetFloatv(GL_COLOR_CLEAR_VALUE, clear_color);
            glDisable(GL_DEPTH_TEST);
            glEnable(GL_SCISSOR_TEST);
            glScissor(minimap_x - border, minimap_y - border,
                      minimap_rect->width + 2 * border,
                      minimap_rect->height + 2 * border);
            glClearColor(0.025F, 0.035F, 0.045F, 1.0F);
            glClear(GL_COLOR_BUFFER_BIT);
            glDisable(GL_SCISSOR_TEST);
            glClearColor(clear_color[0], clear_color[1], clear_color[2],
                         clear_color[3]);

            glViewport(minimap_x, minimap_y, minimap_rect->width,
                       minimap_rect->height);
            impl_->draw_raster_texture(
                *impl_->course_minimap,
                options.course_minimap_marker_uv.has_value(),
                options.course_minimap_marker_uv.value_or(
                    std::array<float, 2U>{}),
                minimap_rect->width, minimap_rect->height);
            glViewport(0, 0, width, height);
            glEnable(GL_DEPTH_TEST);
        }
    }
    if (options.show_liga_stage_selector) {
        impl_->draw_liga_stage_selector(options.selected_course_resource,
                                        width, height);
    }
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

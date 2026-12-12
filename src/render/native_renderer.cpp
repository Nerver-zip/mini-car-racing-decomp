#include "mcr/render/native_gl_config.hpp"
#define GL_GLEXT_PROTOTYPES 1
#include <GL/glcorearb.h>

#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_ghost_blend.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/material_diagnostic.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace mcr::render {
namespace {

[[nodiscard]] std::uint64_t elapsed_nanoseconds(
    std::chrono::steady_clock::time_point start) noexcept {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start).count());
}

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

[[nodiscard]] std::array<float, 16> multiply(const std::array<float, 16>& a,
                                             const std::array<float, 16>& b) {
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

struct GpuVertex {
    float position[3]{};
    float color[3]{};
    float normal[3]{};
    float texel_coordinate[2]{};
    std::int32_t texture_layer{-1};
    std::int32_t shade_level{31};
};

struct TextureVertex {
    float position[2]{};
    float texcoord[2]{};
};

struct ScanlineCpuFace {
    std::array<std::array<float, 3>, 4> positions{};
    std::array<std::uint32_t, 4> projection_indices{};
    std::array<std::int16_t, 4> u{};
    std::array<std::int16_t, 4> v{};
    std::array<std::uint8_t, 3> flat_rgb{};
    std::array<std::uint8_t, 3> shadow_flat_rgb{};
    std::array<std::uint8_t, 3> flat_source_rgb{};
    std::uint8_t corner_count{};
    std::int32_t texture_layer{-1};
    std::int32_t shade_level{31};
    bool wheel{};
    std::uint8_t wheel_id{};
};

[[nodiscard]] std::array<float, 3> face_normal(
    const std::array<float, 3>& a, const std::array<float, 3>& b,
    const std::array<float, 3>& c) noexcept {
    const auto abx = b[0] - a[0];
    const auto aby = b[1] - a[1];
    const auto abz = b[2] - a[2];
    const auto acx = c[0] - a[0];
    const auto acy = c[1] - a[1];
    const auto acz = c[2] - a[2];
    const auto x = aby * acz - abz * acy;
    const auto y = abz * acx - abx * acz;
    const auto z = abx * acy - aby * acx;
    const auto length = std::sqrt(x * x + y * y + z * z);
    if (length <= 1.0e-10F) return {0.0F, 0.0F, 1.0F};
    return {x / length, y / length, z / length};
}

constexpr const char* mesh_vertex_shader = R"glsl(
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

constexpr const char* mesh_fragment_shader = R"glsl(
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

constexpr const char* texture_vertex_shader = R"glsl(
#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexcoord;
out vec2 vTexcoord;
void main() {
    gl_Position = vec4(aPosition, 0.0, 1.0);
    vTexcoord = aTexcoord;
}
)glsl";

constexpr const char* texture_fragment_shader = R"glsl(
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

constexpr const char* scanline_frame_fragment_shader = R"glsl(
#version 330 core
in vec2 vTexcoord;
uniform sampler2D uFrame;
out vec4 outColor;
void main() {
    outColor = texture(uFrame, vTexcoord);
}
)glsl";

} // namespace

struct NativeRenderer::Impl {
    struct GpuDrawQuery {
        GLuint id{};
        bool pending{};
    };

    static constexpr std::size_t gpu_draw_query_capacity = 8U;

    struct GpuScene {
        GLuint solid_vao{};
        GLuint solid_vbo{};
        GLuint solid_ebo{};
        GLsizei solid_count{};
        GLuint wire_vao{};
        GLuint wire_vbo{};
        GLuint wire_ebo{};
        GLsizei wire_count{};
        GLuint wheel_vao{};
        GLuint wheel_vbo{};
        GLuint wheel_ebo{};
        GLsizei wheel_count{};
        std::size_t wheel_instance_count{};
        std::uint32_t wheel_projection_base{};
        GLuint palette_texture{};
        GLuint indexed_texture_array{};
        std::vector<GLuint> index_textures;
        std::vector<std::array<std::uint32_t, 2>> texture_sizes;
        std::vector<GLint> texture_masks;
        std::vector<GLint> texture_palette_bases;
        std::vector<ScanlineCpuFace> scanline_faces;
        std::vector<formats::AsphaltDuellMeshVertex> projection_vertices;
        std::vector<DiagnosticTexture> scanline_textures;
        std::vector<std::uint8_t> scanline_palette;

        ~GpuScene() {
            if (!index_textures.empty())
                glDeleteTextures(static_cast<GLsizei>(index_textures.size()), index_textures.data());
            if (indexed_texture_array != 0U) glDeleteTextures(1, &indexed_texture_array);
            if (palette_texture != 0U) glDeleteTextures(1, &palette_texture);
            if (solid_ebo != 0U) glDeleteBuffers(1, &solid_ebo);
            if (solid_vbo != 0U) glDeleteBuffers(1, &solid_vbo);
            if (solid_vao != 0U) glDeleteVertexArrays(1, &solid_vao);
            if (wire_ebo != 0U) glDeleteBuffers(1, &wire_ebo);
            if (wire_vbo != 0U) glDeleteBuffers(1, &wire_vbo);
            if (wire_vao != 0U) glDeleteVertexArrays(1, &wire_vao);
            if (wheel_ebo != 0U) glDeleteBuffers(1, &wheel_ebo);
            if (wheel_vbo != 0U) glDeleteBuffers(1, &wheel_vbo);
            if (wheel_vao != 0U) glDeleteVertexArrays(1, &wheel_vao);
        }
    };

    SDL_Window* window{};
    bool owns_window{};
    SDL_GLContext context{};
    GLuint mesh_program{};
    GLuint texture_program{};
    GLuint scanline_frame_program{};
    GLuint scanline_frame_texture{};
    int scanline_frame_texture_width{};
    int scanline_frame_texture_height{};
    GLuint screen_overlay_texture{};
    std::size_t screen_overlay_width{};
    std::size_t screen_overlay_height{};
    GLuint background_texture{};
    std::size_t background_width{};
    std::size_t background_height{};
    int last_viewport_x{};
    int last_viewport_y{};
    int last_viewport_width{};
    int last_viewport_height{};
    std::vector<std::uint16_t> background_pixels;
    std::optional<NativePickerProjection> race_projection;
    std::optional<NativeVisibilityRuns> race_visibility;
    std::int32_t race_visibility_top{};
    std::uint16_t race_visibility_mask{};
    std::optional<NativeVisibilityRuns> ground_shadow_runs;
    std::vector<NativeProjectedVertex> ground_shadow_polygon;
    std::int32_t ground_shadow_top{};
    std::uint16_t ground_shadow_mask{};
    std::optional<std::uint16_t> ground_shadow_flat_color;
    std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>
        race_smoke_noise_table{[]() {
            std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth> t{};
            t.fill(128U);
            return t;
        }()};
    std::vector<NativeSmokeRibbonQuad> race_smoke_ribbons;
    std::vector<NativeSortedSmoke> race_sorted_smoke;
    std::optional<NativeRaceGhost> race_ghost;
    std::vector<NativeRaceOpponent> race_opponents;
    std::vector<std::unique_ptr<GpuScene>> race_opponent_scenes;
    std::vector<NativeRaceWeaponQuad> race_weapon_quads;
    std::vector<NativeRaceWeaponMesh> race_weapon_meshes;
    std::vector<NativeRaceEffectSprite> race_effect_sprites;
    bool race_projection_clipping_succeeded{};
    GLuint texture_vao{};
    GLuint texture_vbo{};
    GLuint texture_ebo{};
    std::unique_ptr<GpuScene> scene;
    std::unique_ptr<GpuScene> race_ghost_scene;
    std::string graphics_info;
    bool last_draw_was_scanline{};
    bool scanline_native_viewport_clipping_succeeded{};
    std::size_t scanline_geometry_pixels{};
    std::size_t scanline_visible_geometry_spans{};
    // Reuse the CPU scanline working set across viewer frames. The race scene
    // is usually static, and resizing these vectors only reallocates when the
    // selected raster/viewport changes.
    std::vector<std::uint8_t> scanline_frame_rgba;
    std::vector<std::uint8_t> scanline_covered;
    std::vector<double> scanline_depth;
    std::vector<std::uint16_t> scanline_supersample_pixels;
    std::vector<std::uint16_t> scanline_resolved_pixels;
    std::vector<std::uint32_t> scanline_packed_pixels;
    NativeRenderProfile profile;
    bool profiling_enabled{};
    std::array<GpuDrawQuery, gpu_draw_query_capacity> gpu_draw_queries{};
    std::size_t next_gpu_draw_query{};

    explicit Impl(const NativeRendererConfig& config) {
        if (!SDL_Init(SDL_INIT_VIDEO)) sdl_error("SDL video initialization failed");
        try {
            if (!configure_native_gl()) {
                sdl_error("SDL OpenGL attribute setup failed");
            }
            auto flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
            if (config.hidden) flags |= SDL_WINDOW_HIDDEN;
            window = config.window;
            if (window == nullptr) {
                window = SDL_CreateWindow(config.title.c_str(), config.width,
                                          config.height, flags);
                owns_window = true;
            }
            if (window == nullptr) sdl_error("SDL window creation failed");
            context = SDL_GL_CreateContext(window);
            if (context == nullptr) sdl_error("OpenGL context creation failed");
            if (!SDL_GL_MakeCurrent(window, context)) sdl_error("OpenGL context activation failed");
            (void)SDL_GL_SetSwapInterval(1);

            GLint major = 0;
            GLint minor = 0;
            glGetIntegerv(GL_MAJOR_VERSION, &major);
            glGetIntegerv(GL_MINOR_VERSION, &minor);
            const auto* renderer = glGetString(GL_RENDERER);
            const auto* version = glGetString(GL_VERSION);
            if (renderer == nullptr || version == nullptr || major < 3 ||
                (major == 3 && minor < 3)) {
                throw std::runtime_error("OpenGL 3.3 core is required");
            }
            graphics_info = "OpenGL " + std::to_string(major) + "." +
                std::to_string(minor) + " / " +
                reinterpret_cast<const char*>(renderer);

            mesh_program = make_program(mesh_vertex_shader, mesh_fragment_shader);
            texture_program = make_program(texture_vertex_shader, texture_fragment_shader);
            scanline_frame_program = make_program(
                texture_vertex_shader, scanline_frame_fragment_shader);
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
                reinterpret_cast<void*>(offsetof(TextureVertex, position)));
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(TextureVertex),
                reinterpret_cast<void*>(offsetof(TextureVertex, texcoord)));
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

    ~Impl() { cleanup(); }

    void cleanup() noexcept {
        if (context != nullptr && window != nullptr) (void)SDL_GL_MakeCurrent(window, context);
        race_ghost_scene.reset();
        scene.reset();
        std::array<GLuint, gpu_draw_query_capacity> query_ids{};
        GLsizei query_count = 0;
        for (const auto& query : gpu_draw_queries) {
            if (query.id != 0U) query_ids[static_cast<std::size_t>(query_count++)] = query.id;
        }
        if (query_count != 0)
            glDeleteQueries(query_count, query_ids.data());
        if (texture_ebo != 0U) glDeleteBuffers(1, &texture_ebo);
        if (texture_vbo != 0U) glDeleteBuffers(1, &texture_vbo);
        if (texture_vao != 0U) glDeleteVertexArrays(1, &texture_vao);
        if (scanline_frame_texture != 0U) glDeleteTextures(1, &scanline_frame_texture);
        if (screen_overlay_texture != 0U) glDeleteTextures(1, &screen_overlay_texture);
        if (background_texture != 0U) glDeleteTextures(1, &background_texture);
        if (scanline_frame_program != 0U) glDeleteProgram(scanline_frame_program);
        if (texture_program != 0U) glDeleteProgram(texture_program);
        if (mesh_program != 0U) glDeleteProgram(mesh_program);
        if (context != nullptr) SDL_GL_DestroyContext(context);
        context = nullptr;
        if (owns_window && window != nullptr) SDL_DestroyWindow(window);
        window = nullptr;
        // Balance this renderer's video initialization without shutting down
        // other SDL windows and audio owned by an embedding application.
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    void make_current() const {
        if (!SDL_GL_MakeCurrent(window, context)) sdl_error("OpenGL context activation failed");
    }

    void set_profiling_enabled(bool enabled) {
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

    void collect_gpu_draw_queries() noexcept {
        for (auto& query : gpu_draw_queries) {
            if (query.id == 0U || !query.pending) continue;
            GLint available = GL_FALSE;
            glGetQueryObjectiv(query.id, GL_QUERY_RESULT_AVAILABLE, &available);
            if (available != GL_TRUE) continue;
            GLuint64 elapsed = 0U;
            glGetQueryObjectui64v(query.id, GL_QUERY_RESULT, &elapsed);
            profile.gpu_draw_call_nanoseconds +=
                static_cast<std::uint64_t>(elapsed);
            ++profile.gpu_draw_call_samples;
            query.pending = false;
        }
    }

    [[nodiscard]] int begin_gpu_draw_query() noexcept {
        if (!profiling_enabled) return -1;
        for (std::size_t offset = 0U; offset < gpu_draw_queries.size(); ++offset) {
            const auto index = (next_gpu_draw_query + offset) %
                               gpu_draw_queries.size();
            auto& query = gpu_draw_queries[index];
            if (query.id == 0U || query.pending) continue;
            glBeginQuery(GL_TIME_ELAPSED, query.id);
            next_gpu_draw_query = (index + 1U) % gpu_draw_queries.size();
            return static_cast<int>(index);
        }
        ++profile.gpu_draw_call_samples_skipped;
        return -1;
    }

    void end_gpu_draw_query(int index) noexcept {
        if (index < 0) return;
        glEndQuery(GL_TIME_ELAPSED);
        gpu_draw_queries[static_cast<std::size_t>(index)].pending = true;
    }

    void draw_elements(GLenum mode, GLsizei count, GLenum type,
                       const void* indices) noexcept {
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

    void draw_background(int x, int y, int width, int height) {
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
            {{ 1.0F, -1.0F}, {1.0F, 1.0F}},
            {{ 1.0F,  1.0F}, {1.0F, 0.0F}},
            {{-1.0F,  1.0F}, {0.0F, 0.0F}},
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

    [[nodiscard]] std::unique_ptr<GpuScene> make_scene(
        const VehicleMesh& mesh, const DiagnosticMaterial& material) {
        auto gpu = std::make_unique<GpuScene>();
        gpu->projection_vertices = mesh.source_vertices;
        std::vector<GpuVertex> expanded;
        std::vector<std::uint32_t> expanded_indices;
        gpu->scanline_faces.reserve(mesh.faces.size() +
            (mesh.native_wheels ? mesh.native_wheels->faces.size() : 0U));
        expanded.reserve(mesh.triangle_indices.size());
        expanded_indices.reserve(mesh.triangle_indices.size());
        constexpr std::array<std::array<std::size_t, 3>, 2> triangulation{{
            {0, 1, 2}, {0, 2, 3},
        }};
        for (const auto& face : mesh.faces) {
            const auto raw = face.raw_color_components;
            const auto is_textured = native_face_uses_texture(face);
            if (is_textured && face.texture_selector >= material.textures.size()) {
                throw std::runtime_error("textured face selects a missing indexed texture");
            }
            const auto texture_layer = is_textured
                ? static_cast<std::int32_t>(face.texture_selector) : -1;
            const auto triangles = face.corner_count == 3U ? 1U : 2U;
            std::array<std::array<float, 3>, 3> face_positions{};
            for (std::size_t corner = 0; corner < 3U; ++corner) {
                face_positions[corner] = viewer_position(mesh, face.vertex_indices[corner]);
            }
            const auto normal = face_normal(
                face_positions[0], face_positions[1], face_positions[2]);
            constexpr std::array<float, 3> light_direction{0.36F, -0.42F, 0.83F};
            const auto light_length = std::sqrt(
                light_direction[0] * light_direction[0] +
                light_direction[1] * light_direction[1] +
                light_direction[2] * light_direction[2]);
            const auto diffuse = std::abs(
                normal[0] * light_direction[0] +
                normal[1] * light_direction[1] +
                normal[2] * light_direction[2]) / light_length;
            const auto brightness = 0.30F + 0.70F * diffuse;
            const auto shade_level = static_cast<std::int32_t>(std::clamp(
                std::lround(brightness * 36.0F - 5.0F), 5L, 31L));
            const auto flat_rgb = expand_native_face_color(
                observed_wine_rgb565_pixel_format(), raw,
                static_cast<std::uint32_t>(shade_level));
            ScanlineCpuFace scanline_face;
            scanline_face.corner_count = face.corner_count;
            scanline_face.texture_layer = texture_layer;
            scanline_face.shade_level = shade_level;
            scanline_face.flat_source_rgb = raw;
            scanline_face.flat_rgb = flat_rgb;
            scanline_face.shadow_flat_rgb = expand_native_face_color(
                observed_wine_rgb565_pixel_format(), raw, 5U);
            for (std::size_t corner = 0; corner < face.corner_count; ++corner) {
                scanline_face.positions[corner] = viewer_position(
                    mesh, face.vertex_indices[corner]);
                scanline_face.projection_indices[corner] = face.vertex_indices[corner];
                const auto packed = face.packed_corner_words[corner];
                scanline_face.u[corner] = std::bit_cast<std::int16_t>(
                    static_cast<std::uint16_t>(packed & 0xffffU));
                scanline_face.v[corner] = std::bit_cast<std::int16_t>(
                    static_cast<std::uint16_t>(packed >> 16U));
            }
            gpu->scanline_faces.push_back(scanline_face);
            const std::array<float, 3> color{
                flat_rgb[0] / 255.0F, flat_rgb[1] / 255.0F,
                flat_rgb[2] / 255.0F,
            };
            for (std::size_t t = 0; t < triangles; ++t) {
                std::array<std::array<float, 3>, 3> positions{};
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const auto face_corner = triangulation[t][corner];
                    positions[corner] = viewer_position(
                        mesh, face.vertex_indices[face_corner]);
                }
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const auto face_corner = triangulation[t][corner];
                    GpuVertex vertex;
                    std::copy(positions[corner].begin(), positions[corner].end(), vertex.position);
                    std::copy(color.begin(), color.end(), vertex.color);
                    std::copy(normal.begin(), normal.end(), vertex.normal);
                    const auto texcoord = native_texture_coordinate(
                        face.packed_corner_words[face_corner]);
                    vertex.texel_coordinate[0] = texcoord.u;
                    vertex.texel_coordinate[1] = texcoord.v;
                    vertex.texture_layer = texture_layer;
                    vertex.shade_level = shade_level;
                    expanded.push_back(vertex);
                    expanded_indices.push_back(static_cast<std::uint32_t>(expanded_indices.size()));
                }
            }
        }
        if (expanded_indices.empty() || expanded_indices.size() >
            static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
            throw std::runtime_error("vehicle has no drawable triangles or exceeds OpenGL limits");
        }

        gpu->solid_count = static_cast<GLsizei>(expanded_indices.size());
        glGenVertexArrays(1, &gpu->solid_vao);
        glGenBuffers(1, &gpu->solid_vbo);
        glGenBuffers(1, &gpu->solid_ebo);
        glBindVertexArray(gpu->solid_vao);
        glBindBuffer(GL_ARRAY_BUFFER, gpu->solid_vbo);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(expanded.size() * sizeof(GpuVertex)),
            expanded.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->solid_ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(expanded_indices.size() * sizeof(std::uint32_t)),
            expanded_indices.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, position)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, color)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, normal)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, texel_coordinate)));
        glEnableVertexAttribArray(3);
        glVertexAttribIPointer(4, 1, GL_INT, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, texture_layer)));
        glEnableVertexAttribArray(4);
        glVertexAttribIPointer(5, 1, GL_INT, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, shade_level)));
        glEnableVertexAttribArray(5);
        glBindVertexArray(0);

        std::vector<GpuVertex> wire(mesh.source_vertices.size());
        for (std::size_t i = 0; i < mesh.source_vertices.size(); ++i) {
            const auto position = viewer_position(mesh, i);
            std::copy(position.begin(), position.end(), wire[i].position);
            wire[i].color[0] = 0.83F;
            wire[i].color[1] = 0.88F;
            wire[i].color[2] = 0.96F;
            wire[i].normal[2] = 1.0F;
        }
        if (mesh.wire_indices.size() >
            static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
            throw std::runtime_error("vehicle wireframe exceeds OpenGL draw limits");
        }
        gpu->wire_count = static_cast<GLsizei>(mesh.wire_indices.size());
        glGenVertexArrays(1, &gpu->wire_vao);
        glGenBuffers(1, &gpu->wire_vbo);
        glGenBuffers(1, &gpu->wire_ebo);
        glBindVertexArray(gpu->wire_vao);
        glBindBuffer(GL_ARRAY_BUFFER, gpu->wire_vbo);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(wire.size() * sizeof(GpuVertex)), wire.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->wire_ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(mesh.wire_indices.size() * sizeof(std::uint32_t)),
            mesh.wire_indices.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, position)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, color)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, normal)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, texel_coordinate)));
        glEnableVertexAttribArray(3);
        glVertexAttribIPointer(4, 1, GL_INT, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, texture_layer)));
        glEnableVertexAttribArray(4);
        glVertexAttribIPointer(5, 1, GL_INT, sizeof(GpuVertex),
            reinterpret_cast<void*>(offsetof(GpuVertex, shade_level)));
        glEnableVertexAttribArray(5);
        glBindVertexArray(0);

        if (mesh.native_wheels) {
            std::vector<GpuVertex> wheels;
            std::vector<std::uint32_t> wheel_indices;
            const auto& assembly = *mesh.native_wheels;
            const auto wheel_projection_base = static_cast<std::uint32_t>(
                gpu->projection_vertices.size());
            gpu->wheel_projection_base = wheel_projection_base;
            for (const auto& vertex : assembly.vertices) {
                formats::AsphaltDuellMeshVertex source;
                std::array<std::int32_t*, 3> coordinates{
                    &source.x, &source.y, &source.z};
                for (std::size_t axis = 0; axis < coordinates.size(); ++axis) {
                    const auto value = vertex.position[axis];
                    const auto native_integer = std::trunc(value + 0.5);
                    if (!std::isfinite(native_integer) ||
                        native_integer < std::numeric_limits<std::int32_t>::min() ||
                        native_integer > std::numeric_limits<std::int32_t>::max()) {
                        throw std::runtime_error(
                            "generated wheel coordinate exceeds native integer range");
                    }
                    *coordinates[axis] = static_cast<std::int32_t>(native_integer);
                }
                gpu->projection_vertices.push_back(source);
            }
            wheels.reserve(assembly.faces.size() * 6U);
            wheel_indices.reserve(assembly.faces.size() * 6U);
            for (const auto& face : assembly.faces) {
                if (face.corner_count != 3U && face.corner_count != 4U) {
                    throw std::runtime_error("native wheel face has an unsupported corner count");
                }
                const bool is_textured = face.texture_selector < material.textures.size();
                const auto texture_layer = is_textured
                    ? static_cast<std::int32_t>(face.texture_selector) : -1;
                const std::array<float, 3> color = face.texture_selector == 0xffU
                    ? std::array<float, 3>{0.018F, 0.019F, 0.020F}
                    : std::array<float, 3>{0.105F, 0.108F, 0.112F};
                const std::array<std::array<std::size_t, 3>, 2> triangles{{
                    {{0U, 1U, 2U}}, {{0U, 2U, 3U}},
                }};
                const auto triangle_count = face.corner_count == 3U ? 1U : 2U;
                for (std::size_t triangle_index = 0; triangle_index < triangle_count;
                     ++triangle_index) {
                    const auto& triangle = triangles[triangle_index];
                    std::array<std::array<float, 3>, 3> positions{};
                    for (std::size_t corner = 0; corner < 3U; ++corner) {
                        const auto vertex_index = face.vertex_indices[triangle[corner]];
                        positions[corner] = viewer_native_wheel_position(mesh, vertex_index);
                    }
                    const auto normal = face_normal(positions[0], positions[1], positions[2]);
                    constexpr std::array<float, 3> light_direction{0.36F, -0.42F, 0.83F};
                    const auto light_length = std::sqrt(
                        light_direction[0] * light_direction[0] +
                        light_direction[1] * light_direction[1] +
                        light_direction[2] * light_direction[2]);
                    const auto diffuse = std::abs(
                        normal[0] * light_direction[0] +
                        normal[1] * light_direction[1] +
                        normal[2] * light_direction[2]) / light_length;
                    const auto brightness = 0.30F + 0.70F * diffuse;
                    const auto shade_level = static_cast<std::int32_t>(std::clamp(
                        std::lround(brightness * 36.0F - 5.0F), 5L, 31L));
                    if (triangle_index == 0U) {
                        ScanlineCpuFace scanline_face;
                        scanline_face.corner_count = face.corner_count;
                        scanline_face.texture_layer = is_textured
                            ? static_cast<std::int32_t>(face.texture_selector) : -1;
                        scanline_face.shade_level = shade_level;
                        scanline_face.flat_rgb = {
                            static_cast<std::uint8_t>(std::lround(color[0] * 255.0F)),
                            static_cast<std::uint8_t>(std::lround(color[1] * 255.0F)),
                            static_cast<std::uint8_t>(std::lround(color[2] * 255.0F)),
                        };
                        scanline_face.flat_source_rgb = scanline_face.flat_rgb;
                        // Wheel colors are still native-viewer approximations,
                        // but the original flat-face path applies the same
                        // level-5 visibility run to them as to body faces.
                        scanline_face.shadow_flat_rgb = expand_native_face_color(
                            observed_wine_rgb565_pixel_format(),
                            scanline_face.flat_rgb, 5U);
                        scanline_face.wheel = true;
                        scanline_face.wheel_id = face.wheel_id;
                        for (std::size_t face_corner = 0;
                             face_corner < face.corner_count; ++face_corner) {
                            const auto vertex_index = face.vertex_indices[face_corner];
                            scanline_face.positions[face_corner] =
                                viewer_native_wheel_position(mesh, vertex_index);
                            scanline_face.projection_indices[face_corner] =
                                wheel_projection_base + vertex_index;
                            const auto packed = face.packed_corner_words[face_corner];
                            scanline_face.u[face_corner] = std::bit_cast<std::int16_t>(
                                static_cast<std::uint16_t>(packed & 0xffffU));
                            scanline_face.v[face_corner] = std::bit_cast<std::int16_t>(
                                static_cast<std::uint16_t>(packed >> 16U));
                        }
                        gpu->scanline_faces.push_back(scanline_face);
                    }
                    for (std::size_t corner = 0; corner < positions.size(); ++corner) {
                        GpuVertex vertex;
                        std::copy(positions[corner].begin(), positions[corner].end(),
                                  vertex.position);
                        std::copy(color.begin(), color.end(), vertex.color);
                        std::copy(normal.begin(), normal.end(), vertex.normal);
                        const auto face_corner = triangle[corner];
                        const auto texcoord = native_texture_coordinate(
                            face.packed_corner_words[face_corner]);
                        vertex.texel_coordinate[0] = texcoord.u;
                        vertex.texel_coordinate[1] = texcoord.v;
                        vertex.texture_layer = texture_layer;
                        vertex.shade_level = shade_level;
                        wheel_indices.push_back(static_cast<std::uint32_t>(wheels.size()));
                        wheels.push_back(vertex);
                    }
                }
            }
            if (wheel_indices.size() >
                static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
                throw std::runtime_error("native wheel geometry exceeds OpenGL draw limits");
            }
            gpu->wheel_count = static_cast<GLsizei>(wheel_indices.size());
            gpu->wheel_instance_count = assembly.wheels.size();
            glGenVertexArrays(1, &gpu->wheel_vao);
            glGenBuffers(1, &gpu->wheel_vbo);
            glGenBuffers(1, &gpu->wheel_ebo);
            glBindVertexArray(gpu->wheel_vao);
            glBindBuffer(GL_ARRAY_BUFFER, gpu->wheel_vbo);
            glBufferData(GL_ARRAY_BUFFER,
                static_cast<GLsizeiptr>(wheels.size() * sizeof(GpuVertex)),
                wheels.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->wheel_ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                static_cast<GLsizeiptr>(wheel_indices.size() * sizeof(std::uint32_t)),
                wheel_indices.data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                reinterpret_cast<void*>(offsetof(GpuVertex, position)));
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                reinterpret_cast<void*>(offsetof(GpuVertex, color)));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                reinterpret_cast<void*>(offsetof(GpuVertex, normal)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                reinterpret_cast<void*>(offsetof(GpuVertex, texel_coordinate)));
            glEnableVertexAttribArray(3);
            glVertexAttribIPointer(4, 1, GL_INT, sizeof(GpuVertex),
                reinterpret_cast<void*>(offsetof(GpuVertex, texture_layer)));
            glEnableVertexAttribArray(4);
            glVertexAttribIPointer(5, 1, GL_INT, sizeof(GpuVertex),
                reinterpret_cast<void*>(offsetof(GpuVertex, shade_level)));
            glEnableVertexAttribArray(5);
            glBindVertexArray(0);
        }

        if (material.textures.size() > 9U) {
            throw std::runtime_error("vehicle exceeds the renderer's nine texture layers");
        }
        std::vector<std::uint32_t> palette_words = material.raw_palette_words;
        if (palette_words.empty()) {
            palette_words.reserve(256U);
            for (std::uint32_t i = 0; i < 256U; ++i)
                palette_words.push_back((i << 16U) | (i << 8U) | i);
        }
        if (palette_words.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()))
            throw std::runtime_error("vehicle palette exceeds OpenGL texture limits");
        const auto palette = expand_native_intensity_ramp(
            palette_words, observed_wine_rgb565_pixel_format());
        gpu->scanline_palette = palette;
        gpu->scanline_textures = material.textures;
        glGenTextures(1, &gpu->palette_texture);
        glBindTexture(GL_TEXTURE_2D, gpu->palette_texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8,
                     static_cast<GLsizei>(palette_words.size()), 32, 0, GL_RGB,
                     GL_UNSIGNED_BYTE, palette.data());

        gpu->index_textures.resize(material.textures.size(), 0U);
        gpu->texture_sizes.reserve(material.textures.size());
        gpu->texture_masks.reserve(material.textures.size());
        gpu->texture_palette_bases.reserve(material.textures.size());
        if (!gpu->index_textures.empty()) {
            glGenTextures(static_cast<GLsizei>(gpu->index_textures.size()),
                          gpu->index_textures.data());
            glGenTextures(1, &gpu->indexed_texture_array);
            glBindTexture(GL_TEXTURE_2D_ARRAY, gpu->indexed_texture_array);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, 64, 128,
                         static_cast<GLsizei>(material.textures.size()), 0,
                         GL_RED, GL_UNSIGNED_BYTE, nullptr);
        }
        for (std::size_t i = 0; i < material.textures.size(); ++i) {
            const auto& texture = material.textures[i];
            if (texture.width != 64U || texture.height == 0U || texture.height > 128U ||
                !std::has_single_bit(texture.height) ||
                static_cast<std::uint64_t>(texture.width) * texture.height !=
                    texture.sample_bytes.size()) {
                throw std::runtime_error("native texture dimensions do not match indexed data");
            }
            glBindTexture(GL_TEXTURE_2D_ARRAY, gpu->indexed_texture_array);
            const auto mask = texture.opaque_word >> 2U;
            const auto sample_count = static_cast<std::uint64_t>(texture.width) * texture.height;
            if (mask >= sample_count || mask >
                    static_cast<std::uint32_t>(std::numeric_limits<GLint>::max()) ||
                texture.palette_count == 0U ||
                texture.palette_base > palette_words.size() ||
                texture.palette_count > palette_words.size() - texture.palette_base) {
                throw std::runtime_error("native texture address mask exceeds indexed data");
            }
            if (std::any_of(texture.sample_bytes.begin(), texture.sample_bytes.end(),
                [&texture](std::uint8_t sample) { return sample >= texture.palette_count; })) {
                throw std::runtime_error("native texture sample exceeds its palette table");
            }
            gpu->texture_masks.push_back(static_cast<GLint>(mask));
            gpu->texture_palette_bases.push_back(
                static_cast<GLint>(texture.palette_base));
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0,
                static_cast<GLint>(i), 64, static_cast<GLsizei>(texture.height), 1,
                GL_RED, GL_UNSIGNED_BYTE, texture.sample_bytes.data());
            glBindTexture(GL_TEXTURE_2D, gpu->index_textures[i]);
            gpu->texture_sizes.push_back({texture.width, texture.height});
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8,
                static_cast<GLsizei>(texture.width), static_cast<GLsizei>(texture.height),
                0, GL_RED, GL_UNSIGNED_BYTE, texture.sample_bytes.data());
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        const auto error = glGetError();
        if (error != GL_NO_ERROR)
            throw std::runtime_error("OpenGL scene upload failed with error " + std::to_string(error));
        return gpu;
    }

    void draw_scanline_preview(const std::array<float, 16>& mvp,
                               const OrbitCamera& camera,
                               const NativePickerProjection* race_projection_input,
                               bool race_clipping_succeeded,
                               int viewport_x, int viewport_y,
                               int viewport_width, int viewport_height,
                               int display_viewport_width,
                               int display_viewport_height,
                               bool backface_culling,
                               bool reverse_scanline_winding,
                               bool show_native_wheels,
                               const NativePickerProjection* picker_vehicle) {
        const auto setup_start = profiling_enabled
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        scanline_native_viewport_clipping_succeeded = false;
        struct ScreenPoint {
            double x{};
            double y{};
            double depth{};
        };

        const bool race_projection_enabled = race_projection_input != nullptr;
        const auto surface_width = race_projection_enabled && background_texture != 0U
            ? static_cast<int>(background_width) : viewport_width;
        const auto surface_height = race_projection_enabled && background_texture != 0U
            ? static_cast<int>(background_height) : viewport_height;
        const auto render_width = surface_width * 2;
        const int race_rows = race_projection_enabled
            ? race_projection_input->vertical_samples : 1;
        const auto render_height = race_projection_enabled
            ? surface_height * race_rows : surface_height * 2;
        if (surface_width <= 0 || surface_height <= 0 ||
            surface_width > std::numeric_limits<std::int16_t>::max() / 2 ||
            render_height > std::numeric_limits<std::int16_t>::max()) {
            throw std::runtime_error(
                "native scanline preview viewport exceeds signed coordinates");
        }
        std::optional<NativePickerProjection> native_projection;
        double native_min_z = 0.0;
        double native_max_z = 0.0;
        if (race_projection_enabled) {
            native_projection = *race_projection_input;
            scanline_native_viewport_clipping_succeeded =
                race_clipping_succeeded;
        } else if (camera.native_picker_view_enabled()) {
            auto result = picker_vehicle
                ? NativePickerProjectionResult{*picker_vehicle}
                : project_native_picker_geometry(
                      scene->projection_vertices,
                      native_picker_transform_coefficients_8_8(
                          camera.native_picker_transform_angle_degrees()), 2);
            if (const auto* projection =
                    std::get_if<NativePickerProjection>(&result)) {
                native_projection = *projection;
                // The picker draw routine (0x402303..0x402330) passes half the
                // control size to FUN_00413700 as the model origin.
                const auto offset_x = viewport_width / 2;
                const auto offset_y = viewport_height / 2;
                scanline_native_viewport_clipping_succeeded =
                    apply_native_picker_viewport_mode2(
                    *native_projection, viewport_width, viewport_height,
                    offset_x, offset_y);
            } else {
                throw std::runtime_error(
                    "native picker projection has no source vertices");
            }
        }
        if (native_projection) {
            if (native_projection->vertices.empty()) {
                throw std::runtime_error("native projected geometry has no vertices");
            }
            native_min_z = std::numeric_limits<double>::infinity();
            native_max_z = -std::numeric_limits<double>::infinity();
            for (const auto& vertex : native_projection->vertices) {
                const auto z = static_cast<double>(vertex.z_16_16) / 65'536.0;
                native_min_z = std::min(native_min_z, z);
                native_max_z = std::max(native_max_z, z);
            }
        }
        const auto pixel_count = static_cast<std::size_t>(surface_width) *
                                 static_cast<std::size_t>(surface_height);
        const auto render_pixel_count = static_cast<std::size_t>(render_width) *
                                        static_cast<std::size_t>(render_height);
        auto& rgba = scanline_frame_rgba;
        rgba.resize(pixel_count * 4U);
        auto& covered = scanline_covered;
        covered.assign(render_pixel_count, 0U);
        auto& depth = scanline_depth;
        depth.assign(render_pixel_count, 1.0);
        auto& supersample_pixels = scanline_supersample_pixels;
        if (race_projection_enabled) {
            // Coverage gates every read during the mode-1 resolve, so this
            // path can retain the allocation without clearing unused colors.
            supersample_pixels.resize(render_pixel_count);
        } else {
            supersample_pixels.assign(render_pixel_count, 0U);
        }
        const auto pixel_format = observed_wine_rgb565_pixel_format();
        const auto background_pixel = pack_native_rgb_to_16(
            pixel_format, {14U, 18U, 23U});
        auto& resolved_pixels = scanline_resolved_pixels;
        if (background_pixels.empty()) {
            resolved_pixels.assign(pixel_count, background_pixel);
        } else if (background_width == static_cast<std::size_t>(surface_width) &&
                   background_height == static_cast<std::size_t>(surface_height) &&
                   background_pixels.size() == pixel_count) {
            // The race viewport normally uses the course raster at its native
            // size. A contiguous copy is identical to the scaled path below
            // and avoids per-pixel integer divisions on every frame.
            resolved_pixels.resize(pixel_count);
            std::copy(background_pixels.begin(), background_pixels.end(),
                      resolved_pixels.begin());
        } else {
            resolved_pixels.assign(pixel_count, background_pixel);
            for (int y = 0; y < surface_height; ++y) {
                const auto background_y = std::min(
                    static_cast<std::size_t>(y) * background_height /
                        static_cast<std::size_t>(surface_height),
                    background_height - 1U);
                for (int x = 0; x < surface_width; ++x) {
                    const auto background_x = std::min(
                        static_cast<std::size_t>(x) * background_width /
                            static_cast<std::size_t>(surface_width),
                        background_width - 1U);
                    const auto pixel = static_cast<std::size_t>(y) *
                        static_cast<std::size_t>(surface_width) +
                        static_cast<std::size_t>(x);
                    resolved_pixels[pixel] = background_pixels[
                        background_y * background_width + background_x];
                }
            }
        }
        // The background may include HUD rows below the world viewport.
        // Shadow visibility runs and car projections cover the world only.
        const int world_height = race_projection_enabled ? viewport_height : surface_height;
        if (world_height <= 0 || world_height > surface_height)
            throw std::runtime_error("invalid race viewport height");
        auto world_pixels = std::span(resolved_pixels).first(
            static_cast<std::size_t>(world_height) * surface_width);
        if (race_projection_enabled && race_ghost && race_ghost->shadow) {
            const auto& shadow = *race_ghost->shadow;
            if (!apply_native_ground_shadow_rgb565(world_pixels, surface_width, world_height,
                    shadow.polygon, shadow.visibility, shadow.top, shadow.mask, shadow.flat_color))
                throw std::runtime_error("target ground shadow exceeds its bounded surface or runs");
        }
        if (race_projection_enabled) {
            for (const auto& opponent : race_opponents) {
                if (!opponent.shadow) continue;
                const auto& shadow = *opponent.shadow;
                if (!apply_native_ground_shadow_rgb565(
                        world_pixels, surface_width, world_height,
                        shadow.polygon, shadow.visibility, shadow.top,
                        shadow.mask, shadow.flat_color))
                    throw std::runtime_error(
                        "race opponent ground shadow exceeds its bounded surface or runs");
            }
        }
        if (race_projection_enabled && ground_shadow_runs &&
            !apply_native_ground_shadow_rgb565(world_pixels, surface_width, world_height,
                ground_shadow_polygon, *ground_shadow_runs, ground_shadow_top, ground_shadow_mask, ground_shadow_flat_color))
            throw std::runtime_error("race ground shadow exceeds its bounded surface or runs");
        // FUN_00423c50 pass order: terrain + skids (0x423cbb) -> ground shadows
        // (0x423dbc) -> smoke/dust ribbons (0x424093) -> vehicle bodies (0x42410a).
        if (race_projection_enabled && !race_smoke_ribbons.empty() &&
            !composite_native_smoke_ribbons_rgb565(
                resolved_pixels, surface_width, surface_height,
                race_smoke_ribbons, race_smoke_noise_table)) {
            throw std::runtime_error(
                "race smoke/dust ribbons could not be composited into the frame");
        }
        const auto draw_sorted_scene = [&](bool after_car) {
            struct Entry { std::int32_t depth; bool smoke; std::size_t index; };
            std::vector<Entry> entries;
            for (std::size_t i = 0; i < race_weapon_meshes.size(); ++i)
                if (race_weapon_meshes[i].after_car == after_car)
                    entries.push_back({race_weapon_meshes[i].scene_depth, false, i});
            for (std::size_t i = 0; i < race_sorted_smoke.size(); ++i)
                if (race_sorted_smoke[i].vehicle_phase == (after_car ? 2U : 0U))
                    entries.push_back({race_sorted_smoke[i].scene_depth, true, i});
            std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
                return a.depth == b.depth ? a.smoke > b.smoke : a.depth < b.depth;
            });
            for (const auto& entry : entries) {
                if (entry.smoke) {
                    if (!composite_native_smoke_ribbons_rgb565(resolved_pixels, surface_width,
                            surface_height, race_sorted_smoke[entry.index].quads, race_smoke_noise_table))
                        throw std::runtime_error("sorted race smoke rejected its frame buffer");
                    continue;
                }
                const auto& mesh = race_weapon_meshes[entry.index];
                if (!rasterize_original_flat_weapon_mesh_mode1(
                        resolved_pixels, surface_width, surface_height, mesh.vertices,
                        mesh.faces, mesh.transform, mesh.orientation, mesh.light, mesh.origin,
                        mesh.visibility ? &*mesh.visibility : nullptr, mesh.visibility_top,
                        mesh.visibility_mask))
                    throw std::runtime_error("deferred weapon mesh rejected its frame buffer");
            }
        };
        if (race_projection_enabled) draw_sorted_scene(false);
        const auto draw_effect_phase = [&](std::uint8_t phase) {
            for (const auto& sprite : race_effect_sprites) {
                if (sprite.vehicle_phase != phase) continue;
                if (!composite_original_weapon_sprite(
                        resolved_pixels, surface_width, surface_height, sprite.frame,
                        sprite.palette, sprite.left, sprite.top, sprite.layer,
                        sprite.visibility ? &*sprite.visibility : nullptr))
                    throw std::runtime_error("race effect sprite rejected its frame buffer");
            }
        };
        const auto draw_between_cars = [&] {
            struct Entry { std::int32_t depth; bool smoke; std::size_t index; };
            std::vector<Entry> entries;
            for (std::size_t i = 0; i < race_effect_sprites.size(); ++i)
                if (race_effect_sprites[i].vehicle_phase == 1U)
                    entries.push_back({race_effect_sprites[i].scene_depth, false, i});
            for (std::size_t i = 0; i < race_sorted_smoke.size(); ++i)
                if (race_sorted_smoke[i].vehicle_phase == 1U)
                    entries.push_back({race_sorted_smoke[i].scene_depth, true, i});
            std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
                return a.depth < b.depth;
            });
            for (const auto& entry : entries) {
                if (entry.smoke) {
                    if (!composite_native_smoke_ribbons_rgb565(resolved_pixels, surface_width,
                            surface_height, race_sorted_smoke[entry.index].quads, race_smoke_noise_table))
                        throw std::runtime_error("sorted race smoke rejected its frame buffer");
                } else {
                    const auto& sprite = race_effect_sprites[entry.index];
                    if (!composite_original_weapon_sprite(resolved_pixels, surface_width, surface_height,
                            sprite.frame, sprite.palette, sprite.left, sprite.top, sprite.layer,
                            sprite.visibility ? &*sprite.visibility : nullptr))
                        throw std::runtime_error("race effect sprite rejected its frame buffer");
                }
            }
        };
        if (race_projection_enabled) draw_effect_phase(0U);
        scanline_geometry_pixels = 0U;
        scanline_visible_geometry_spans = 0U;

        const auto face_raster_start = profiling_enabled
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        if (profiling_enabled) {
            profile.scanline_setup_cpu_nanoseconds +=
                elapsed_nanoseconds(setup_start);
        }
        // Both original paths sort faces and keep no per-pixel depth.
        const bool painter_order =
            race_projection_enabled || picker_vehicle != nullptr;
        const auto raster_car = [&](const GpuScene* car_scene,
                                    const NativePickerProjection* projection,
                                    const NativeVisibilityRuns* visibility_runs,
                                    std::int32_t visibility_top,
                                    std::uint16_t visibility_mask,
                                    bool count_spans) {
            std::vector<std::size_t> face_order;
            face_order.reserve(car_scene->scanline_faces.size());
            for (std::size_t face_index = 0U;
                 face_index < car_scene->scanline_faces.size(); ++face_index) {
                face_order.push_back(face_index);
            }
            if (painter_order) {
                const auto average_projected_depth = [&](const ScanlineCpuFace& face) {
                    std::int64_t sum = 0;
                    for (std::size_t corner = 0U; corner < face.corner_count; ++corner) {
                        const auto vertex_index = face.projection_indices[corner];
                        if (vertex_index >= projection->vertices.size()) {
                            return std::numeric_limits<std::int32_t>::max();
                        }
                        sum += projection->vertices[vertex_index].z_16_16;
                    }
                    return static_cast<std::int32_t>(
                        sum / static_cast<std::int64_t>(face.corner_count));
                };
                // FUN_00414140 uses a bottom-up merge sort on the integer average
                // projected depth. Its strict '<' comparison takes the right run
                // first on equal depths, so equal-depth faces are ordered by
                // descending submission index. Match that tie rule: it affects
                // overlapping tire/body spans. The source path has no per-pixel Z.
                std::stable_sort(face_order.begin(), face_order.end(),
                    [&](std::size_t left, std::size_t right) {
                        const auto left_depth = average_projected_depth(
                            car_scene->scanline_faces[left]);
                        const auto right_depth = average_projected_depth(
                            car_scene->scanline_faces[right]);
                        return left_depth == right_depth
                            ? left > right
                            : left_depth < right_depth;
                    });
            }

            const bool native_face_culling_available = painter_order &&
                projection->native_face_visibility.size() ==
                    car_scene->scanline_faces.size();
            for (const auto face_index : face_order) {
                const auto& face = car_scene->scanline_faces[face_index];
                const bool has_original_light = projection &&
                    projection->native_face_light_levels.size() ==
                        car_scene->scanline_faces.size();
                const auto face_level = has_original_light
                    ? static_cast<std::int32_t>(
                          projection->native_face_light_levels[face_index])
                    : face.shade_level;
                const auto lit_flat = has_original_light
                    ? expand_native_face_color(observed_wine_rgb565_pixel_format(),
                                               face.flat_source_rgb, face_level)
                    : face.flat_rgb;
                if (face.wheel && !show_native_wheels) continue;
                if (backface_culling && !reverse_scanline_winding &&
                    native_face_culling_available &&
                    projection->native_face_visibility[face_index] == 0U) {
                    continue;
                }
                std::array<NativeProjectedVertex, 4> projected{};
                std::array<ScreenPoint, 4> screen{};
                bool projectable = true;
                for (std::size_t corner = 0; corner < face.corner_count; ++corner) {
                    double screen_x = 0.0;
                    double screen_y = 0.0;
                    double screen_depth = 0.5;
                    if (projection) {
                        const auto vertex_index = face.projection_indices[corner];
                        if (vertex_index >= projection->vertices.size()) {
                            projectable = false;
                            break;
                        }
                        const auto& point = projection->vertices[vertex_index];
                        const auto native_x =
                            static_cast<double>(point.x_16_16) / 65'536.0;
                        const auto native_y = static_cast<double>(point.y);
                        const auto native_z =
                            static_cast<double>(point.z_16_16) / 65'536.0;
                        screen_x = static_cast<double>(
                            projection->bounds.x_origin) * 2.0 + native_x;
                        screen_y = static_cast<double>(
                            projection->bounds.y_origin) *
                            (race_projection_enabled ? race_rows : 2) + native_y;
                        const auto z_range = std::max(native_max_z - native_min_z, 1.0);
                        const auto normalized_depth =
                            (native_z - native_min_z) / z_range;
                        // The mode-1 projected Z grows toward the viewer, while
                        // the local depth buffer treats smaller values as nearer.
                        screen_depth = 0.9 - normalized_depth * 0.8;
                    } else {
                        const auto& p = face.positions[corner];
                        const double clip_x = static_cast<double>(mvp[0]) * p[0] +
                            static_cast<double>(mvp[4]) * p[1] +
                            static_cast<double>(mvp[8]) * p[2] + mvp[12];
                        const double clip_y = static_cast<double>(mvp[1]) * p[0] +
                            static_cast<double>(mvp[5]) * p[1] +
                            static_cast<double>(mvp[9]) * p[2] + mvp[13];
                        const double clip_z = static_cast<double>(mvp[2]) * p[0] +
                            static_cast<double>(mvp[6]) * p[1] +
                            static_cast<double>(mvp[10]) * p[2] + mvp[14];
                        const double clip_w = static_cast<double>(mvp[3]) * p[0] +
                            static_cast<double>(mvp[7]) * p[1] +
                            static_cast<double>(mvp[11]) * p[2] + mvp[15];
                        if (!std::isfinite(clip_x) || !std::isfinite(clip_y) ||
                            !std::isfinite(clip_z) || !std::isfinite(clip_w) ||
                            clip_w <= 1.0e-9) {
                            projectable = false;
                            break;
                        }
                        const auto ndc_x = clip_x / clip_w;
                        const auto ndc_y = clip_y / clip_w;
                        const auto ndc_z = clip_z / clip_w;
                        if (ndc_z < -1.0 || ndc_z > 1.0) {
                            projectable = false;
                            break;
                        }
                        screen_x = (ndc_x * 0.5 + 0.5) * render_width;
                        screen_y = (0.5 - ndc_y * 0.5) * render_height;
                        screen_depth = ndc_z * 0.5 + 0.5;
                    }
                    const auto fixed_x = std::trunc(screen_x * 65'536.0);
                    const auto integer_y = std::trunc(screen_y);
                    if (!std::isfinite(fixed_x) ||
                        fixed_x < std::numeric_limits<std::int32_t>::min() ||
                        fixed_x > std::numeric_limits<std::int32_t>::max() ||
                        integer_y < std::numeric_limits<std::int16_t>::min() ||
                        integer_y > std::numeric_limits<std::int16_t>::max()) {
                        projectable = false;
                        break;
                    }
                    projected[corner] = {
                        static_cast<std::int32_t>(fixed_x),
                        static_cast<std::int16_t>(integer_y),
                        face.u[corner], face.v[corner],
                    };
                    screen[corner] = {screen_x, screen_y, screen_depth};
                }
                if (!projectable) continue;

                if (backface_culling &&
                    (!native_face_culling_available || reverse_scanline_winding)) {
                    const auto area_top_down =
                        (screen[1].x - screen[0].x) *
                            (screen[2].y - screen[0].y) -
                        (screen[1].y - screen[0].y) *
                            (screen[2].x - screen[0].x);
                    // OpenGL's default front face is CCW in bottom-left window
                    // coordinates, the inverse sign of this top-left image space.
                    const bool rejected_winding = reverse_scanline_winding
                        ? area_top_down <= 0.0 : area_top_down >= 0.0;
                    if (rejected_winding) continue;
                }

                const auto raster = rasterize_native_projected_polygon(
                    std::span<const NativeProjectedVertex>(projected.data(),
                                                           face.corner_count),
                    render_width, race_projection_enabled ? world_height * race_rows : render_height);
                if (!std::holds_alternative<std::vector<NativeScanlineSpan>>(raster)) {
                    throw std::runtime_error(
                        "native scanline preview encountered an unsupported projected face");
                }
                const auto& spans = std::get<std::vector<NativeScanlineSpan>>(raster);
                const auto triangle_depth = [&](std::size_t a, std::size_t b,
                                                std::size_t c, double x, double y)
                    -> std::optional<double> {
                    const auto& p0 = screen[a];
                    const auto& p1 = screen[b];
                    const auto& p2 = screen[c];
                    const auto denominator =
                        (p1.y - p2.y) * (p0.x - p2.x) +
                        (p2.x - p1.x) * (p0.y - p2.y);
                    if (std::abs(denominator) < 1.0e-12) return std::nullopt;
                    const auto w0 = ((p1.y - p2.y) * (x - p2.x) +
                                     (p2.x - p1.x) * (y - p2.y)) / denominator;
                    const auto w1 = ((p2.y - p0.y) * (x - p2.x) +
                                     (p0.x - p2.x) * (y - p2.y)) / denominator;
                    const auto w2 = 1.0 - w0 - w1;
                    return w0 * p0.depth + w1 * p1.depth + w2 * p2.depth;
                };

                for (const auto& span : spans) {
                    bool span_visible = !race_projection_enabled || !visibility_runs;
                    for (auto x = static_cast<std::int32_t>(span.left_x);
                         x < span.right_x; ++x) {
                        std::uint16_t run_code = 0;
                        if (race_projection_enabled && visibility_runs) {
                            const auto code = native_visibility_mode1_code(
                                *visibility_runs, visibility_top, x,
                                span.y / race_rows);
                            if (!code || (*code & visibility_mask) != 0U) continue;
                            run_code = *code;
                            span_visible = true;
                        }
                        const auto sample_x = static_cast<double>(x) + 0.5;
                        const auto sample_y = static_cast<double>(span.y) + 0.5;
                        auto interpolated_depth = triangle_depth(
                            0U, 1U, 2U, sample_x, sample_y);
                        if (!interpolated_depth && face.corner_count == 4U) {
                            interpolated_depth = triangle_depth(
                                0U, 2U, 3U, sample_x, sample_y);
                        }
                        if (!interpolated_depth) continue;
                        const auto pixel = static_cast<std::size_t>(span.y) *
                            static_cast<std::size_t>(render_width) +
                            static_cast<std::size_t>(x);
                        if (!painter_order &&
                            *interpolated_depth > depth[pixel]) {
                            continue;
                        }

                        std::array<std::uint8_t, 3> color = (run_code & 1U) != 0U
                            ? face.shadow_flat_rgb : lit_flat;
                        if (face.texture_layer >= 0) {
                            const auto layer = static_cast<std::size_t>(face.texture_layer);
                            if (layer >= car_scene->scanline_textures.size()) continue;
                            const auto& texture = car_scene->scanline_textures[layer];
                            auto packed_uv = span.packed_uv +
                                span.packed_uv_step *
                                    static_cast<std::uint32_t>(x - span.left_x);
                            const auto sample_index = native_scanline_sample_index(
                                packed_uv, texture.opaque_word,
                                texture.sample_bytes.size());
                            if (!sample_index) continue;
                            const auto palette_index =
                                static_cast<std::size_t>(texture.palette_base) +
                                texture.sample_bytes[*sample_index];
                            const auto palette_width = car_scene->scanline_palette.size() /
                                                       (32U * 3U);
                            if (palette_index >= palette_width) continue;
                            const auto palette_offset =
                                (static_cast<std::size_t>(std::clamp(
                                     (run_code & 1U) != 0U ? 5 : face_level, 0, 31)) * palette_width +
                                 palette_index) * 3U;
                            color = {car_scene->scanline_palette[palette_offset],
                                     car_scene->scanline_palette[palette_offset + 1U],
                                     car_scene->scanline_palette[palette_offset + 2U]};
                        }
                        covered[pixel] = 1U;
                        if (!painter_order) {
                            depth[pixel] = *interpolated_depth;
                        }
                        supersample_pixels[pixel] =
                            pack_native_rgb_to_16(pixel_format, color);
                    }
                    if (span_visible && count_spans) ++scanline_visible_geometry_spans;
                }
            }

        };
        // The ghost is resolved into the frame with its own blend, before or
        // after the player's car according to their draw order.
        const auto draw_ghost = [&] {
            const auto& ghost = *race_ghost;
            covered.assign(render_pixel_count, 0U);
            raster_car(race_ghost_scene ? race_ghost_scene.get() : scene.get(), &ghost.projection,
                       ghost.visibility ? &*ghost.visibility : nullptr,
                       ghost.visibility_top, ghost.visibility_mask, false);
            for (int y = 0; y < surface_height; ++y) {
                for (int x = 0; x < surface_width; ++x) {
                    const auto first = static_cast<std::size_t>(y * race_rows) *
                        static_cast<std::size_t>(render_width) +
                        static_cast<std::size_t>(x) * 2U;
                    const auto sample = [&](std::size_t index) {
                        return covered[index] != 0U ? supersample_pixels[index]
                                                    : std::uint16_t{0U};
                    };
                    auto& destination = resolved_pixels[
                        static_cast<std::size_t>(y) *
                            static_cast<std::size_t>(surface_width) +
                        static_cast<std::size_t>(x)];
                    const auto below = first + static_cast<std::size_t>(render_width);
                    if (ghost.opaque) {
                        const std::array<std::uint16_t, 4U> values{
                            sample(first), sample(first + 1U),
                            race_rows == 2 ? sample(below) : sample(first),
                            race_rows == 2 ? sample(below + 1U) : sample(first + 1U)};
                        destination = native_opaque_car_2x2_rgb565(values, destination);
                    } else destination = race_rows == 2
                        ? native_ghost_2x2_rgb565(
                              {sample(first), sample(first + 1U), sample(below),
                               sample(below + 1U)},
                              destination)
                        : native_ghost_rgb565(sample(first), sample(first + 1U),
                                              destination);
                }
            }
            covered.assign(render_pixel_count, 0U);
        };
        const auto draw_opponents = [&](bool over_player) {
            for (const auto& opponent : race_opponents) {
                if (opponent.over_player != over_player) continue;
                if (opponent.scene_index >= race_opponent_scenes.size() ||
                    !race_opponent_scenes[opponent.scene_index]) {
                    throw std::runtime_error("race opponent has no prepared model scene");
                }
                covered.assign(render_pixel_count, 0U);
                raster_car(race_opponent_scenes[opponent.scene_index].get(),
                           &opponent.projection,
                           opponent.visibility ? &*opponent.visibility : nullptr,
                           opponent.visibility_top, opponent.visibility_mask,
                           false);
                for (int y = 0; y < surface_height; ++y) {
                    for (int x = 0; x < surface_width; ++x) {
                        const auto first = static_cast<std::size_t>(y * race_rows) *
                            static_cast<std::size_t>(render_width) +
                            static_cast<std::size_t>(x) * 2U;
                        const auto sample = [&](std::size_t index) {
                            return covered[index] != 0U
                                ? supersample_pixels[index] : std::uint16_t{0U};
                        };
                        const auto below = first +
                            static_cast<std::size_t>(render_width);
                        const std::array<std::uint16_t, 4U> values{
                            sample(first), sample(first + 1U),
                            race_rows == 2 ? sample(below) : sample(first),
                            race_rows == 2 ? sample(below + 1U) : sample(first + 1U)};
                        auto& destination = resolved_pixels[
                            static_cast<std::size_t>(y) *
                                static_cast<std::size_t>(surface_width) +
                            static_cast<std::size_t>(x)];
                        destination = native_opaque_car_2x2_rgb565(values,
                                                                  destination);
                    }
                }
            }
            covered.assign(render_pixel_count, 0U);
        };
        const bool ghost_enabled = race_projection_enabled && race_ghost.has_value();
        if (ghost_enabled && !race_ghost->over_player) draw_ghost();
        if (race_projection_enabled && !race_opponents.empty())
            draw_opponents(false);
        if (race_projection_enabled && (!ghost_enabled || !race_ghost->over_player))
            draw_between_cars();
        raster_car(scene.get(), native_projection ? &*native_projection : nullptr,
                   race_visibility ? &*race_visibility : nullptr,
                   race_visibility_top, race_visibility_mask, true);

        if (profiling_enabled) {
            profile.face_raster_cpu_nanoseconds +=
                elapsed_nanoseconds(face_raster_start);
        }
        const auto resolve_start = profiling_enabled
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        if (race_projection_enabled && race_rows == 1) {
            auto& packed_pixels = scanline_packed_pixels;
            packed_pixels.resize(static_cast<std::size_t>(surface_width) *
                                 static_cast<std::size_t>(surface_height));
            for (int y = 0; y < surface_height; ++y) {
                for (int x = 0; x < surface_width; ++x) {
                    const auto first = static_cast<std::size_t>(y) *
                        static_cast<std::size_t>(render_width) +
                        static_cast<std::size_t>(x) * 2U;
                    const auto second = first + 1U;
                    const auto color0 = covered[first] != 0U
                        ? supersample_pixels[first] : std::uint16_t{0U};
                    const auto color1 = covered[second] != 0U
                        ? supersample_pixels[second] : std::uint16_t{0U};
                    const auto packed_index = static_cast<std::size_t>(y) *
                        static_cast<std::size_t>(surface_width) +
                        static_cast<std::size_t>(x);
                    // Write every slot, including uncovered pairs as zero:
                    // the resolver scans the whole buffer on each frame.
                    packed_pixels[packed_index] =
                        static_cast<std::uint32_t>(color0) |
                        (static_cast<std::uint32_t>(color1) << 16U);
                }
            }
            if (!resolve_native_2x1_rgb16(
                    packed_pixels, static_cast<std::size_t>(surface_width),
                    static_cast<std::size_t>(surface_height), resolved_pixels,
                    static_cast<std::size_t>(surface_width), 0U, 0U,
                    pixel_format)) {
                throw std::runtime_error(
                    "native mode-1 RGB565 scanline resolve rejected its frame buffers");
            }
        } else {
          if (race_projection_enabled) {
              for (std::size_t i = 0U; i < render_pixel_count; ++i)
                  if (covered[i] == 0U) supersample_pixels[i] = 0U;
          }
          if (!resolve_native_2x_rgb16(
                       supersample_pixels, static_cast<std::size_t>(render_width),
                       static_cast<std::size_t>(render_height), resolved_pixels,
                       static_cast<std::size_t>(surface_width), 0U, 0U,
                       pixel_format)) {
              throw std::runtime_error(
                  "native 2x RGB565 scanline resolve rejected its frame buffers");
          }
        }
        std::vector<std::uint8_t> player_covered;
        const bool opponents_over_player = std::any_of(
            race_opponents.begin(), race_opponents.end(),
            [](const NativeRaceOpponent& opponent) { return opponent.over_player; });
        if ((ghost_enabled && race_ghost->over_player) || opponents_over_player) {
            player_covered = covered;
            draw_between_cars();
            if (opponents_over_player) draw_opponents(true);
            if (ghost_enabled && race_ghost->over_player) draw_ghost();
            covered.swap(player_covered);
        }
        if (race_projection_enabled) {
            draw_sorted_scene(true);
            draw_effect_phase(2U);
            for (const auto& quad : race_weapon_quads) {
                if (quad.width != surface_width || quad.height > surface_height ||
                    !rasterize_original_weapon_visual_unoccluded(
                        resolved_pixels, quad.width, quad.height,
                        quad.vertices, quad.lookup, quad.palette, quad.hidden)) {
                    throw std::runtime_error("deferred weapon quad rejected its frame buffer");
                }
            }
        }
        for (int y = 0; y < surface_height; ++y) {
            for (int x = 0; x < surface_width; ++x) {
                const auto pixel = static_cast<std::size_t>(y) *
                    static_cast<std::size_t>(surface_width) +
                    static_cast<std::size_t>(x);
                const auto source_x = static_cast<std::size_t>(x) * 2U;
                const auto source_y = static_cast<std::size_t>(y) *
                    (race_projection_enabled
                         ? static_cast<std::size_t>(race_rows) : 2U);
                const auto source_row = source_y *
                    static_cast<std::size_t>(render_width) + source_x;
                const bool pixel_covered = race_projection_enabled && race_rows == 1
                    ? (covered[source_row] != 0U || covered[source_row + 1U] != 0U)
                    : (covered[source_row] != 0U ||
                       covered[source_row + 1U] != 0U ||
                       covered[source_row + static_cast<std::size_t>(render_width)] != 0U ||
                       covered[source_row + static_cast<std::size_t>(render_width) + 1U] != 0U);
                if (pixel_covered) {
                    ++scanline_geometry_pixels;
                }
                const auto color = unpack_observed_rgb565_from_16(
                    resolved_pixels[pixel]);
                rgba[pixel * 4U] = color[0];
                rgba[pixel * 4U + 1U] = color[1];
                rgba[pixel * 4U + 2U] = color[2];
                rgba[pixel * 4U + 3U] = 255U;
            }
        }

        if (profiling_enabled) {
            profile.scanline_resolve_cpu_nanoseconds +=
                elapsed_nanoseconds(resolve_start);
        }
        const auto texture_upload_start = profiling_enabled
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, scanline_frame_texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (scanline_frame_texture_width == surface_width &&
            scanline_frame_texture_height == surface_height) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, surface_width,
                            surface_height, GL_RGBA, GL_UNSIGNED_BYTE,
                            rgba.data());
        } else {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, surface_width,
                         surface_height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         rgba.data());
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
        glViewport(viewport_x, viewport_y, display_viewport_width,
                   display_viewport_height);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glBindVertexArray(texture_vao);
        const std::array<TextureVertex, 4> quad{{
            {{-1.0F, -1.0F}, {0.0F, 1.0F}},
            {{ 1.0F, -1.0F}, {1.0F, 1.0F}},
            {{ 1.0F,  1.0F}, {1.0F, 0.0F}},
            {{-1.0F,  1.0F}, {0.0F, 0.0F}},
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

    void draw_atlas(int width, int height, bool grayscale) {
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
};

NativeRenderer::NativeRenderer(const NativeRendererConfig& config)
    : impl_(std::make_unique<Impl>(config)) {}
NativeRenderer::~NativeRenderer() = default;
NativeRenderer::NativeRenderer(NativeRenderer&&) noexcept = default;
NativeRenderer& NativeRenderer::operator=(NativeRenderer&&) noexcept = default;

SDL_Window* NativeRenderer::window() const noexcept {
    return impl_ == nullptr ? nullptr : impl_->window;
}

std::string NativeRenderer::graphics_description() const {
    return impl_ == nullptr ? std::string{} : impl_->graphics_info;
}

void NativeRenderer::replace_background_rgb565(
    std::size_t width, std::size_t height,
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
    if (maximum_texture_size <= 0 ||
        width > static_cast<std::size_t>(maximum_texture_size) ||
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
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
            static_cast<GLsizei>(width), static_cast<GLsizei>(height),
            GL_RGB, GL_UNSIGNED_SHORT_5_6_5, pixels.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB565,
            static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0,
            GL_RGB, GL_UNSIGNED_SHORT_5_6_5, pixels.data());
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
    if (impl_->background_texture != 0U)
        glDeleteTextures(1, &impl_->background_texture);
    impl_->background_texture = 0U;
    impl_->background_width = 0U;
    impl_->background_height = 0U;
    impl_->background_pixels.clear();
}

void NativeRenderer::draw_screen_overlay_rgb565(
    std::size_t width, std::size_t height,
    std::span<const std::uint16_t> pixels) {
    draw_screen_overlay_rgb565_alpha(width, height, pixels, 256U);
}

void NativeRenderer::draw_screen_overlay_rgb565_alpha(
    std::size_t width, std::size_t height,
    std::span<const std::uint16_t> pixels, std::uint16_t alpha_0_to_256) {
    if (alpha_0_to_256 > 256U) {
        throw std::invalid_argument("RGB565 screen overlay alpha exceeds 256");
    }
    if (width == 0U || height == 0U ||
        width > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        height > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        width > std::numeric_limits<std::size_t>::max() / height ||
        width * height > std::numeric_limits<std::size_t>::max() / 4U ||
        pixels.size() != width * height) {
        throw std::invalid_argument(
            "RGB565 screen overlay dimensions do not match its pixels");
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
    if (maximum_texture_size <= 0 ||
        width > static_cast<std::size_t>(maximum_texture_size) ||
        height > static_cast<std::size_t>(maximum_texture_size)) {
        throw std::invalid_argument(
            "RGB565 screen overlay exceeds the OpenGL texture limit");
    }
    std::vector<std::uint8_t> rgba(width * height * 4U, 0U);
    const auto alpha_8 = static_cast<std::uint8_t>(
        (static_cast<unsigned>(alpha_0_to_256) * 255U + 128U) / 256U);
    for (std::size_t i = 0U; i < pixels.size(); ++i) {
        const auto pixel = pixels[i];
        if (pixel == 0U) continue;
        const auto red = static_cast<std::uint8_t>((pixel >> 11U) & 0x1fU);
        const auto green = static_cast<std::uint8_t>((pixel >> 5U) & 0x3fU);
        const auto blue = static_cast<std::uint8_t>(pixel & 0x1fU);
        rgba[i * 4U] = static_cast<std::uint8_t>((red << 3U) | (red >> 2U));
        rgba[i * 4U + 1U] = static_cast<std::uint8_t>(
            (green << 2U) | (green >> 4U));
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
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
            static_cast<GLsizei>(width), static_cast<GLsizei>(height),
            GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
            static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0,
            GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        impl_->screen_overlay_width = width;
        impl_->screen_overlay_height = height;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    glViewport(impl_->last_viewport_x, impl_->last_viewport_y,
               impl_->last_viewport_width, impl_->last_viewport_height);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(impl_->scanline_frame_program);
    glUniform1i(glGetUniformLocation(impl_->scanline_frame_program, "uFrame"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target_texture);
    glBindVertexArray(impl_->texture_vao);
    constexpr std::array<TextureVertex, 4U> quad{{
        {{-1.0F, -1.0F}, {0.0F, 1.0F}},
        {{ 1.0F, -1.0F}, {1.0F, 1.0F}},
        {{ 1.0F,  1.0F}, {1.0F, 0.0F}},
        {{-1.0F,  1.0F}, {0.0F, 0.0F}},
    }};
    glBindBuffer(GL_ARRAY_BUFFER, impl_->texture_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
        static_cast<GLsizeiptr>(quad.size() * sizeof(TextureVertex)), quad.data());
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

void NativeRenderer::begin_letterboxed_frame(std::size_t image_width,
                                             std::size_t image_height) {
    if (image_width == 0U || image_height == 0U) {
        throw std::invalid_argument("letterboxed frame has no size");
    }
    impl_->make_current();
    int width = 0;
    int height = 0;
    if (!SDL_GetWindowSizeInPixels(impl_->window, &width, &height))
        sdl_error("could not query drawable size");
    width = std::max(width, 1);
    height = std::max(height, 1);
    const double scale = std::min(
        static_cast<double>(width) / static_cast<double>(image_width),
        static_cast<double>(height) / static_cast<double>(image_height));
    impl_->last_viewport_width = std::max(1, static_cast<int>(std::lround(
        scale * static_cast<double>(image_width))));
    impl_->last_viewport_height = std::max(1, static_cast<int>(std::lround(
        scale * static_cast<double>(image_height))));
    impl_->last_viewport_x = (width - impl_->last_viewport_width) / 2;
    impl_->last_viewport_y = (height - impl_->last_viewport_height) / 2;
    glViewport(0, 0, width, height);
    glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void NativeRenderer::draw_screen_overlay_rgba(
    std::size_t width, std::size_t height,
    std::span<const std::uint8_t> rgba) {
    if (width == 0U || height == 0U ||
        width > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        height > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        width > std::numeric_limits<std::size_t>::max() / height ||
        width * height > std::numeric_limits<std::size_t>::max() / 4U ||
        rgba.size() != width * height * 4U) {
        throw std::invalid_argument(
            "RGBA screen overlay dimensions do not match its pixels");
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
    if (maximum_texture_size <= 0 ||
        width > static_cast<std::size_t>(maximum_texture_size) ||
        height > static_cast<std::size_t>(maximum_texture_size)) {
        throw std::invalid_argument(
            "RGBA screen overlay exceeds the OpenGL texture limit");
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
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
            static_cast<GLsizei>(width), static_cast<GLsizei>(height),
            GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
            static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0,
            GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        impl_->screen_overlay_width = width;
        impl_->screen_overlay_height = height;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    glViewport(impl_->last_viewport_x, impl_->last_viewport_y,
               impl_->last_viewport_width, impl_->last_viewport_height);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(impl_->scanline_frame_program);
    glUniform1i(glGetUniformLocation(impl_->scanline_frame_program, "uFrame"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target_texture);
    glBindVertexArray(impl_->texture_vao);
    constexpr std::array<TextureVertex, 4U> quad{{
        {{-1.0F, -1.0F}, {0.0F, 1.0F}},
        {{ 1.0F, -1.0F}, {1.0F, 1.0F}},
        {{ 1.0F,  1.0F}, {1.0F, 0.0F}},
        {{-1.0F,  1.0F}, {0.0F, 0.0F}},
    }};
    glBindBuffer(GL_ARRAY_BUFFER, impl_->texture_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
        static_cast<GLsizeiptr>(quad.size() * sizeof(TextureVertex)), quad.data());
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

void NativeRenderer::replace_race_projection(
    const NativePickerProjection& projection,
    bool viewport_clipping_succeeded) {
    if (projection.vertices.empty() || projection.bounds.width <= 0 ||
        projection.bounds.height <= 0) {
        throw std::invalid_argument("race projection must have visible bounds and vertices");
    }
    if (impl_->scene == nullptr || projection.vertices.size() !=
            impl_->scene->projection_vertices.size()) {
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

void NativeRenderer::replace_race_visibility(NativeVisibilityRuns runs,
                                             std::int32_t top,
                                             std::uint16_t mask) {
    impl_->race_visibility = std::move(runs);
    impl_->race_visibility_top = top;
    impl_->race_visibility_mask = mask;
}

void NativeRenderer::clear_race_visibility() {
    impl_->race_visibility.reset();
}

void NativeRenderer::replace_race_ground_shadow(
    std::vector<NativeProjectedVertex> polygon, NativeVisibilityRuns runs,
    std::int32_t top, std::uint16_t mask, std::optional<std::uint16_t> flat_color) {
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
    std::span<const std::uint8_t,
              kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth> noise_table) {
    std::copy(noise_table.begin(), noise_table.end(),
              impl_->race_smoke_noise_table.begin());
}

void NativeRenderer::replace_race_smoke_ribbons(
    std::vector<NativeSmokeRibbonQuad> quads) {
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

void NativeRenderer::replace_race_effect_sprites(std::vector<NativeRaceEffectSprite> sprites) {
    impl_->race_effect_sprites = std::move(sprites);
}

void NativeRenderer::replace_race_weapon_quads(std::vector<NativeRaceWeaponQuad> quads) {
    impl_->race_weapon_quads = std::move(quads);
}

void NativeRenderer::clear_race_ghost() {
    impl_->race_ghost.reset();
}

void NativeRenderer::clear_race_smoke_ribbons() {
    impl_->race_smoke_ribbons.clear();
}

void NativeRenderer::replace_scene(const VehicleMesh& mesh,
                                   const DiagnosticMaterial& material) {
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

void NativeRenderer::replace_race_ghost_scene(const VehicleMesh& mesh,
                                              const DiagnosticMaterial& material) {
    impl_->make_current();
    impl_->race_ghost_scene = impl_->make_scene(mesh, material);
}

void NativeRenderer::replace_race_opponent_scenes(
    std::span<const NativeRaceOpponentScene> scenes) {
    if (scenes.size() > 7U)
        throw std::invalid_argument("race opponent scene count exceeds the supported roster");
    impl_->make_current();
    std::vector<std::unique_ptr<Impl::GpuScene>> replacements;
    replacements.reserve(scenes.size());
    for (const auto& source : scenes) {
        if (!source.mesh || !source.material)
            throw std::invalid_argument("race opponent scene is missing its model or material");
        replacements.push_back(impl_->make_scene(*source.mesh, *source.material));
    }
    impl_->race_opponent_scenes = std::move(replacements);
    impl_->race_opponents.clear();
}

void NativeRenderer::replace_race_opponents(
    std::vector<NativeRaceOpponent> opponents) {
    if (opponents.size() > 7U)
        throw std::invalid_argument("race opponent count exceeds the prepared model scenes");
    for (const auto& opponent : opponents) {
        if (opponent.scene_index >= impl_->race_opponent_scenes.size() ||
            opponent.projection.vertices.empty() ||
            (opponent.projection.vertical_samples != 1 &&
             opponent.projection.vertical_samples != 2))
            throw std::invalid_argument("invalid race opponent projection");
    }
    impl_->race_opponents = std::move(opponents);
}

void NativeRenderer::draw(const OrbitCamera& camera,
                          const NativeFrameOptions& options) {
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
    if (impl_->background_texture != 0U) {
        const auto raster_aspect = static_cast<double>(impl_->background_width) /
                                   static_cast<double>(impl_->background_height);
        const auto region_aspect = static_cast<double>(main_width) /
                                  static_cast<double>(height);
        if (region_aspect > raster_aspect) {
            viewport_width = std::max(1, static_cast<int>(std::lround(
                static_cast<double>(height) * raster_aspect)));
            viewport_x = (main_width - viewport_width) / 2;
        } else {
            viewport_height = std::max(1, static_cast<int>(std::lround(
                static_cast<double>(main_width) / raster_aspect)));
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
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    impl_->draw_background(viewport_x, viewport_y, viewport_width, viewport_height);
    if (impl_->background_texture != 0U)
        glClear(GL_DEPTH_BUFFER_BIT);
    glViewport(viewport_x, viewport_y, viewport_width, viewport_height);
    if (options.backface_culling) glEnable(GL_CULL_FACE);
    else glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    const auto matrices = camera.matrices(viewport_width, viewport_height);
    const auto mvp = multiply(matrices.projection, matrices.view);
    if (options.race_projection_preview && !impl_->race_projection) {
        throw std::runtime_error(
            "race projection preview was requested without a captured projection");
    }
    impl_->scanline_native_viewport_clipping_succeeded =
        options.race_projection_preview
            ? impl_->race_projection_clipping_succeeded : false;
    impl_->last_draw_was_scanline = (options.native_scanline_preview ||
                                     options.race_projection_preview) &&
                                    !options.wireframe;
    if (impl_->last_draw_was_scanline) {
        impl_->draw_scanline_preview(mvp, camera,
                                     options.race_projection_preview
                                         ? &*impl_->race_projection : nullptr,
                                     impl_->race_projection_clipping_succeeded,
                                     viewport_x, viewport_y,
                                     options.race_projection_preview &&
                                             impl_->background_texture != 0U
                                         ? static_cast<int>(impl_->background_width)
                                         : viewport_width,
                                     options.race_projection_preview &&
                                             impl_->background_texture != 0U
                                         ? options.race_viewport_height.value_or(
                                               static_cast<int>(impl_->background_height))
                                         : viewport_height,
                                     viewport_width, viewport_height,
                                     options.backface_culling,
                                     options.reverse_scanline_winding,
                                     options.show_native_wheels,
                                     options.picker_vehicle_projection
                                         ? &*options.picker_vehicle_projection
                                         : nullptr);
    } else {
    glUseProgram(impl_->mesh_program);
    glUniformMatrix4fv(glGetUniformLocation(impl_->mesh_program, "uMvp"),
                       1, GL_FALSE, mvp.data());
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
              impl_->scene->texture_palette_bases.end(),
              texture_palette_bases.begin());
    glUniform1iv(glGetUniformLocation(impl_->mesh_program, "uTexturePaletteBases[0]"),
                 static_cast<GLsizei>(texture_palette_bases.size()),
                 texture_palette_bases.data());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, impl_->scene->indexed_texture_array);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, impl_->scene->palette_texture);
    if (options.wireframe) {
        glBindVertexArray(impl_->scene->wire_vao);
        impl_->draw_elements(GL_LINES, impl_->scene->wire_count,
                             GL_UNSIGNED_INT, nullptr);
    } else {
        glBindVertexArray(impl_->scene->solid_vao);
        impl_->draw_elements(GL_TRIANGLES, impl_->scene->solid_count,
                             GL_UNSIGNED_INT, nullptr);
        if (options.show_native_wheels && impl_->scene->wheel_count > 0) {
            glBindVertexArray(impl_->scene->wheel_vao);
            impl_->draw_elements(GL_TRIANGLES, impl_->scene->wheel_count,
                                 GL_UNSIGNED_INT, nullptr);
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
    impl_->profile.present_swap_nanoseconds += elapsed_nanoseconds(swap_start);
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
    for (const auto& query : impl_->gpu_draw_queries) {
        if (query.pending) ++result.gpu_draw_call_samples_pending;
    }
    return result;
}

std::vector<std::uint8_t> NativeRenderer::read_rgba(int& width, int& height) {
    impl_->make_current();
    if (!SDL_GetWindowSizeInPixels(impl_->window, &width, &height))
        sdl_error("could not query drawable size");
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
    glReadPixels(0, 0, main_width, safe_height, GL_DEPTH_COMPONENT, GL_FLOAT,
                 depth.data());
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL depth read failed");
    return static_cast<std::size_t>(std::count_if(depth.begin(), depth.end(),
        [](float value) { return value < 0.99999F; }));
}

std::size_t NativeRenderer::read_visible_geometry_span_count(int width, int height) {
    impl_->make_current();
    if (impl_->last_draw_was_scanline) {
        return impl_->scanline_visible_geometry_spans;
    }
    return read_geometry_coverage_pixels(width, height) == 0U ? 0U : 1U;
}

bool NativeRenderer::native_viewport_clipping_succeeded() const noexcept {
    return impl_ != nullptr &&
           impl_->scanline_native_viewport_clipping_succeeded;
}

} // namespace mcr::render

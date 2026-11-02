#define GL_GLEXT_PROTOTYPES 1
#include <GL/glcorearb.h>

#include "mcr/render/native_renderer.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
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

} // namespace

struct NativeRenderer::Impl {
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
        GLuint palette_texture{};
        GLuint indexed_texture_array{};
        std::vector<GLuint> index_textures;
        std::vector<std::array<std::uint32_t, 2>> texture_sizes;
        std::vector<GLint> texture_masks;
        std::vector<GLint> texture_palette_bases;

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
    SDL_GLContext context{};
    GLuint mesh_program{};
    GLuint texture_program{};
    GLuint texture_vao{};
    GLuint texture_vbo{};
    GLuint texture_ebo{};
    std::unique_ptr<GpuScene> scene;
    std::string graphics_info;

    explicit Impl(const NativeRendererConfig& config) {
        // The diagnostic renderer does not require a particular transfer function.
        // Let GLX choose any compatible visual, including llvmpipe's headless ones.
        (void)SDL_SetHint(SDL_HINT_OPENGL_FORCE_SRGB_FRAMEBUFFER, "skip");
        if (!SDL_Init(SDL_INIT_VIDEO)) sdl_error("SDL video initialization failed");
        try {
            if (!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) ||
                !SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3) ||
                !SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) ||
                !SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) ||
                !SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24)) {
                sdl_error("SDL OpenGL attribute setup failed");
            }
            auto flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
            if (config.hidden) flags |= SDL_WINDOW_HIDDEN;
            window = SDL_CreateWindow(config.title.c_str(), config.width,
                                      config.height, flags);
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
            glGenVertexArrays(1, &texture_vao);
            glGenBuffers(1, &texture_vbo);
            glGenBuffers(1, &texture_ebo);
            if (texture_vao == 0U || texture_vbo == 0U || texture_ebo == 0U)
                throw std::runtime_error("OpenGL texture preview buffer allocation failed");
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
        scene.reset();
        if (texture_ebo != 0U) glDeleteBuffers(1, &texture_ebo);
        if (texture_vbo != 0U) glDeleteBuffers(1, &texture_vbo);
        if (texture_vao != 0U) glDeleteVertexArrays(1, &texture_vao);
        if (texture_program != 0U) glDeleteProgram(texture_program);
        if (mesh_program != 0U) glDeleteProgram(mesh_program);
        if (context != nullptr) SDL_GL_DestroyContext(context);
        context = nullptr;
        if (window != nullptr) SDL_DestroyWindow(window);
        window = nullptr;
        SDL_Quit();
    }

    void make_current() const {
        if (!SDL_GL_MakeCurrent(window, context)) sdl_error("OpenGL context activation failed");
    }

    [[nodiscard]] std::unique_ptr<GpuScene> make_scene(
        const VehicleMesh& mesh, const DiagnosticMaterial& material) {
        auto gpu = std::make_unique<GpuScene>();
        std::vector<GpuVertex> expanded;
        std::vector<std::uint32_t> expanded_indices;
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
            glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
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

void NativeRenderer::replace_scene(const VehicleMesh& mesh,
                                   const DiagnosticMaterial& material) {
    impl_->make_current();
    auto replacement = impl_->make_scene(mesh, material);
    impl_->scene.swap(replacement);
}

void NativeRenderer::draw(const OrbitCamera& camera,
                          const NativeFrameOptions& options) {
    impl_->make_current();
    if (impl_->scene == nullptr) throw std::runtime_error("no GPU vehicle is loaded");
    const auto width = std::max(options.width, 1);
    const auto height = std::max(options.height, 1);
    const auto main_width = options.show_texture_atlas ? std::max(width * 3 / 4, 1) : width;
    glViewport(0, 0, width, height);
    glClearColor(0.055F, 0.070F, 0.090F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glViewport(0, 0, main_width, height);
    if (options.backface_culling) glEnable(GL_CULL_FACE);
    else glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    const auto matrices = camera.matrices(main_width, height);
    const auto mvp = multiply(matrices.projection, matrices.view);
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
        glDrawElements(GL_LINES, impl_->scene->wire_count, GL_UNSIGNED_INT, nullptr);
    } else {
        glBindVertexArray(impl_->scene->solid_vao);
        glDrawElements(GL_TRIANGLES, impl_->scene->solid_count, GL_UNSIGNED_INT, nullptr);
        if (options.show_native_wheels && impl_->scene->wheel_count > 0) {
            glBindVertexArray(impl_->scene->wheel_vao);
            glDrawElements(GL_TRIANGLES, impl_->scene->wheel_count,
                           GL_UNSIGNED_INT, nullptr);
        }
    }
    glBindVertexArray(0);
    glUseProgram(0);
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
    SDL_GL_SwapWindow(impl_->window);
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
    const auto main_width = std::clamp(width * 3 / 4, 1, std::max(width, 1));
    const auto safe_height = std::max(height, 1);
    std::vector<float> depth(static_cast<std::size_t>(main_width) * safe_height, 1.0F);
    glReadPixels(0, 0, main_width, safe_height, GL_DEPTH_COMPONENT, GL_FLOAT,
                 depth.data());
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL depth read failed");
    return static_cast<std::size_t>(std::count_if(depth.begin(), depth.end(),
        [](float value) { return value < 0.99999F; }));
}

} // namespace mcr::render

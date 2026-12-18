#pragma once

#include "mcr/render/native_gl_config.hpp"
#include "mcr/render/gl_api.hpp"

#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/native_visibility_runs.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mcr::render {

// The public API owns one implementation. Its OpenGL resources and scratch
// buffers stay alive across frames, including menu overlays and race views.
struct NativeRenderer::Impl {
    struct FaceRasterizer;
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

        GpuScene() = default;
        GpuScene(const GpuScene &) = delete;
        GpuScene &operator=(const GpuScene &) = delete;
        ~GpuScene();

        void upload_wheels(const VehicleMesh &mesh, const DiagnosticMaterial &material);
        void upload_textures(const DiagnosticMaterial &material);
    };

    SDL_Window *window{};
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
    // A race frame is composed here once, then scaled into the window.
    // Diagnostic 3D views draw straight to the window instead.
    GLuint picture_framebuffer{};
    GLuint picture_texture{};
    Extent picture_size{}; // allocated pixels
    Extent internal_override{};
    OutputPolicy output_policy{};
    Presentation picture{};
    bool picture_active{};
    bool picture_on_window{};
    int last_viewport_x{};
    int last_viewport_y{};
    int last_viewport_width{};
    int last_viewport_height{};
    std::vector<std::uint16_t> background_pixels;
    std::optional<NativePickerProjection> race_projection;
    std::optional<NativeVisibilityRuns> race_visibility;
    std::int32_t race_visibility_top{};
    std::uint16_t race_visibility_mask{};
    std::optional<NativeRaceShadow> ground_shadow;
    std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth> race_smoke_noise_table{
        []() {
            std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth> t{};
            t.fill(128U);
            return t;
        }()};
    std::vector<NativeSmokeRibbonQuad> race_smoke_ribbons;
    std::vector<NativeSortedSmoke> race_sorted_smoke;
    std::optional<NativeRaceGhost> race_ghost;
    std::vector<NativeRaceOpponent> race_opponents;
    std::vector<NativeRaceShadow> race_opponent_shadows;
    std::vector<std::unique_ptr<GpuScene>> race_opponent_scenes;
    std::vector<NativeRaceTracer> race_tracers;
    std::vector<NativeRaceWeaponQuad> race_weapon_quads;
    std::vector<NativeRaceWeaponMesh> race_weapon_meshes;
    std::vector<NativeRaceDebris> race_debris;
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
    std::vector<std::uint16_t> split_screen_pixels;
    NativeRenderProfile profile;
    bool profiling_enabled{};
    std::array<GpuDrawQuery, gpu_draw_query_capacity> gpu_draw_queries{};
    std::size_t next_gpu_draw_query{};

    [[nodiscard]] static std::uint64_t
    elapsed_nanoseconds(std::chrono::steady_clock::time_point start) noexcept;
    [[noreturn]] static void sdl_error(const char *action);
    explicit Impl(const NativeRendererConfig &config);
    ~Impl();
    void cleanup() noexcept;
    void make_current() const;
    void set_profiling_enabled(bool enabled);
    void collect_gpu_draw_queries() noexcept;
    [[nodiscard]] int begin_gpu_draw_query() noexcept;
    void end_gpu_draw_query(int index) noexcept;
    void draw_elements(GLenum mode, GLsizei count, GLenum type, const void *indices) noexcept;
    void begin_picture(Extent logical);
    void bind_picture() noexcept;
    // Scale the picture into the window's back buffer, once per change.
    void place_picture_on_window();
    void leave_picture() noexcept;
    void draw_background(int x, int y, int width, int height);
    [[nodiscard]] std::unique_ptr<GpuScene> make_scene(const VehicleMesh &mesh,
                                                       const DiagnosticMaterial &material);
    void draw_scanline_preview(const std::array<float, 16> &mvp, const OrbitCamera &camera,
                               const NativePickerProjection *race_projection_input,
                               bool race_clipping_succeeded, int viewport_x, int viewport_y,
                               int viewport_width, int viewport_height, int display_viewport_width,
                               int display_viewport_height, bool backface_culling,
                               bool reverse_scanline_winding, bool show_native_wheels,
                               const NativePickerProjection *picker_vehicle,
                               const NativeRaceHud &race_hud,
                               const NativeRaceViewport *race_viewport);
    void draw_atlas(int width, int height, bool grayscale);
    void prepare_ground(int surface_width, int surface_height, int world_height,
                        bool race_projection_enabled, std::uint16_t background_pixel);
    void upload_frame(int viewport_x, int viewport_y, int display_viewport_width,
                      int display_viewport_height, int surface_width, int surface_height);
};

} // namespace mcr::render

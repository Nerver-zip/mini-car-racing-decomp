#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::hd {

inline constexpr int track_lighting_schema = 1;
inline constexpr std::size_t max_track_lights = 2048U;
inline constexpr std::size_t max_gpu_lights = 64U;

enum class LightKind : std::uint8_t { point = 0, spot = 1 };
enum class LightingQuality : std::uint8_t { low = 0, medium = 1, high = 2 };

struct EnvLight {
    LightKind kind{LightKind::point};
    std::array<float, 3> position{};
    std::array<float, 3> color{1.0F, 1.0F, 1.0F};
    float intensity{1.0F};
    float range{4.0F};
    std::array<float, 3> direction{0.0F, 0.0F, -1.0F};
    float inner_cone_deg{28.0F};
    float outer_cone_deg{52.0F};
    bool affects_ground{false};
    bool affects_vehicles{true};
    int layer{-1}; // -1 all layers, 0 ground, 1 bridge
    float pulse_hz{0.0F};
    float pulse_depth{0.0F};
    std::string tag;

    friend bool operator==(const EnvLight &, const EnvLight &) = default;
};

struct SkyLight {
    std::array<float, 3> direction{0.62F, 0.50F, 0.78F};
    std::array<float, 3> color{0.18F, 0.22F, 0.34F};

    friend bool operator==(const SkyLight &, const SkyLight &) = default;
};

struct TrackLighting {
    int schema{track_lighting_schema};
    bool enabled{false};
    bool headlights{false};
    std::array<float, 3> ambient{0.14F, 0.17F, 0.26F};
    std::array<float, 3> shade_ambient{0.06F, 0.08F, 0.14F};
    SkyLight sky_light;
    float vehicle_exposure{1.0F};
    float ground_dynamic_scale{1.0F};
    // Share of its brightness that unlit course art keeps while this lighting runs.
    // A night course is baked bright enough to drive without it. Lamp pools stay.
    float ground_exposure{1.0F};
    float specular_strength{1.0F};
    float headlight_scale{1.0F};
    std::string gbuffer; // optional path relative to the lighting JSON
    std::vector<EnvLight> lights;

    friend bool operator==(const TrackLighting &, const TrackLighting &) = default;
};

// Companion 3D surface geometry and albedo map aligned to absolute course pixels.
// geom_rgba:   R,G = octahedral world normal; B,A = 16-bit normalized height Z (hi, lo).
// albedo_rgba: R,G,B = sRGB surface albedo; A = surface specularity/glossiness (0..255).
struct SurfaceGbuf {
    int origin_x{}, origin_y{};
    int map_width{}, map_height{};
    int width{}, height{};
    float z_min{-1.5F}, z_max{3.0F};
    std::vector<std::uint8_t> geom_rgba;
    std::vector<std::uint8_t> albedo_rgba;

    [[nodiscard]] bool valid() const noexcept {
        const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        return width > 0 && height > 0 && map_width > 0 && map_height > 0 && z_max > z_min &&
               geom_rgba.size() == pixels * 4U && albedo_rgba.size() == pixels * 4U;
    }
};

// The lamps of one car in world units from its body's origin (+X right,
// +Y forward, +Z up).
struct VehicleLightRig {
    std::array<std::array<float, 3>, 2> headlights{}; // left, right
    std::array<std::array<float, 3>, 2> taillights{}; // left, right
    std::array<float, 3> headlight_color{1.0F, 0.94F, 0.82F};
    float headlight_intensity{3.6F};
    float headlight_range{5.0F};
    float inner_cone_deg{18.0F};
    float outer_cone_deg{42.0F};
    float pitch_down_rad{0.095F};
    float toe_out_rad{0.055F};
    float fill_intensity{0.42F};
    float fill_range{1.95F};
    // Where the light on the road starts: before and above the lamps, so that a dark
    // gap stays between the bumper and the beams.
    std::array<std::array<float, 3>, 2> beams{}; // left, right
    std::array<float, 3> fill{};
};

// Matches the std140 GpuLight and LightingBlock in src/hd/gl/shaders.hpp.
struct alignas(16) GpuLight {
    std::array<float, 4> pos_range{};   // xyz = world pos, w = range
    std::array<float, 4> color_spec{};  // rgb = color * intensity, w = spec_scale
    std::array<float, 4> dir_inner{};   // xyz = unit aim dir, w = cos(inner) or > 1.5 for point
    std::array<float, 4> outer_flags{}; // x = cos(outer), y = layer, z = ground (2 = its road only), w = vehicles
};

struct alignas(16) GpuLightingBlock {
    std::array<float, 4> ambient{};       // rgb = open ambient, w = enabled (0/1)
    std::array<float, 4> shade_ambient{}; // rgb = shade ambient, w = has_gbuf (0/1)
    std::array<float, 4> sky_dir{};       // xyz = unit sky dir, w = ground_dynamic_scale
    std::array<float, 4> sky_color{};     // rgb = sky color, w = vehicle_exposure
    std::array<float, 4> camera_row0{};   // world -> map_x: dot(xyz, row0.xyz) + row0.w
    std::array<float, 4> camera_row1{};   // world -> map_y: dot(xyz, row1.xyz) + row1.w
    std::array<float, 4> gbuf_rect{};     // origin_x, origin_y, map_width, map_height
    std::array<float, 4> gbuf_z{};        // z_min, z_max, most_shadow_steps, specular_strength
    std::array<float, 4> tone{1.0F, 0.0F, 0.0F, 0.0F}; // exposure, lamps with one shadow
    std::array<std::int32_t, 4> counts{}; // x = ground, y = vehicle_only, z = total, w = flags
    std::array<GpuLight, max_gpu_lights> lights{};
};

static_assert(sizeof(GpuLight) == 64U);
static_assert(sizeof(GpuLightingBlock) == 10U * 16U + max_gpu_lights * 64U);

struct DynamicLightInput {
    LightKind kind{LightKind::point};
    std::array<float, 3> position{};
    std::array<float, 3> color{1.0F, 1.0F, 1.0F};
    float intensity{1.0F};
    float range{4.0F};
    std::array<float, 3> direction{0.0F, 0.0F, -1.0F};
    float inner_cone_deg{20.0F};
    float outer_cone_deg{45.0F};
    float spec_scale{1.0F};
    bool affects_ground{true};
    bool affects_vehicles{true};
    // Only for point lights: walls stop it. The value is its height above its own road,
    // which stands for a road that a bridge deck hides from the shadow map. 0 is no shadow.
    float shadow_height{};
    bool road_only{}; // on the ground: leave out what lies below the road under the lamp
    int layer{-1};
    int priority{0}; // higher stays when culling under budget
    bool steady_rank{}; // inside a priority: by place alone, so that blinking lights keep it
};

struct CullView {
    double x{}, y{}, width{}, height{}; // visible rectangle in course map pixels
    std::array<float, 16> camera_matrix{};
    std::array<float, 2> camera_offsets{};
    double time_seconds{};
    LightingQuality quality{LightingQuality::high};
    bool has_gbuf{};
    std::array<float, 4> gbuf_rect{};
    float gbuf_z_min{-1.5F}, gbuf_z_max{3.0F};
};

// Octahedral unit-normal encoding in [0, 255] x [0, 255].
[[nodiscard]] std::array<std::uint8_t, 2> encode_octahedral(std::array<float, 3> normal) noexcept;
[[nodiscard]] std::array<float, 3> decode_octahedral(std::uint8_t u, std::uint8_t v) noexcept;

// Track lighting JSON serialization and boundary-validated parsing.
[[nodiscard]] TrackLighting parse_track_lighting(std::string_view text);
[[nodiscard]] std::string format_track_lighting(const TrackLighting &lighting);
// Looks for `<course_stem>.lighting.json` beside `course_file` unless `explicit_path` is given.
struct LoadedTrackLighting {
    TrackLighting config;
    std::filesystem::path source_path;
    std::filesystem::path gbuffer_path;
};
[[nodiscard]] std::optional<LoadedTrackLighting>
load_track_lighting(const std::optional<std::filesystem::path> &course_file,
                    const std::optional<std::filesystem::path> &explicit_path = std::nullopt);

// Companion 3D surface G-buffer binary I/O (MCRGBUF1).
[[nodiscard]] std::vector<std::byte> write_surface_gbuf(const SurfaceGbuf &gbuf,
                                                        int albedo_jpeg_quality = 88);
[[nodiscard]] SurfaceGbuf read_surface_gbuf(std::span<const std::byte> bytes);
[[nodiscard]] std::optional<SurfaceGbuf> load_surface_gbuf(const std::filesystem::path &path);

// Synthesizes a coarse road-mesh + heightfield surface G-buffer when a track provides
// lighting JSON without a precomputed .gbuf sidecar.
[[nodiscard]] SurfaceGbuf
build_fallback_gbuf(const formats::AsphaltDuellCoursePayloadView &payload,
                    std::span<const float, 16> camera_matrix,
                    std::array<float, 2> camera_offsets, int origin_x, int origin_y,
                    int map_width, int map_height, int downsample = 4);

// Headlights and taillights on the bodywork of one car, at the lamps painted on
// its model. `faces` index the vertices of `body`: a lamp is where a line along
// the car first meets them.
[[nodiscard]] VehicleLightRig
vehicle_light_rig(std::size_t model_index, const render::NativeRaceBodyPreparedVertices &body,
                  std::span<const render::VehicleFace> faces) noexcept;

// How far from the middle of the view a light is, in course map pixels. Nothing
// when no part of its range can be seen.
[[nodiscard]] std::optional<double>
light_in_view(const CullView &view, const std::array<float, 3> &position, float range) noexcept;

// Culls environmental and dynamic lights against the active viewport and packs
// the std140 GPU lighting block (ground-affecting lights first).
[[nodiscard]] GpuLightingBlock
cull_and_pack_lights(const TrackLighting &lighting, const CullView &view,
                     std::span<const DynamicLightInput> dynamic_lights);

[[nodiscard]] GpuLightingBlock disabled_lighting_block() noexcept;

} // namespace mcr::hd

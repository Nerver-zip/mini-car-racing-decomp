#pragma once

#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/audio/sound_event.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/simulation/course_forces.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"
#include "mcr/simulation/fun_emp_state.hpp"
#include "mcr/simulation/fun_low_health_latch.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::simulation {

inline constexpr double kOriginalTimestepSeconds =
    1.0 / static_cast<double>(kOriginalIntegrationDivisor);
inline constexpr float kOriginalSkidMarkSlipThreshold = 50.0F;
// FUN_0040b460 0x40b581..0x40b5b2: the kind-1 drift-smoke emission gate (`30.0 < +0xa00`)
// precedes the skid-mark gate at 50 (`50.0 < +0xa00`).
inline constexpr float kOriginalDriftSmokeSlipThreshold = 30.0F;
inline constexpr float kOriginalTireScreechSlipThreshold = 30.0F;
// FUN_0040b460 0x40b484..0x40b4ac: `(tick_rate * 3 * 5 * 4) / 100 = 72` ticks at 120 Hz.
inline constexpr std::int32_t kOriginalOffroadSmokeSuppressTicks =
    static_cast<std::int32_t>((kOriginalIntegrationDivisor * 60U) / 100U);
inline constexpr std::size_t kOriginalSkidMarkPoolCapacity = 5000U;

struct OriginalSurfaceParameters {
    float throttle_factor{1.0F};
    float traction_factor{1.0F};
    float drag_factor{1.0F};
};

// Extension of this port for the experimental league, not of the original: a
// face may name a surface in flag bits 2 to 5. Bit 0 (rough ground) and bit 1
// (barrier) keep their meaning. The original courses leave these bits empty,
// so their cars never get here.
enum class ExtraSurface : std::uint8_t { none, ice, mud, grip };
[[nodiscard]] constexpr ExtraSurface extra_surface(std::uint8_t face_flags) noexcept {
    return static_cast<ExtraSurface>((face_flags >> 2U) & 0xFU);
}
[[nodiscard]] constexpr OriginalSurfaceParameters
extra_surface_parameters(ExtraSurface surface, OriginalSurfaceParameters otherwise) noexcept {
    switch (surface) {
    case ExtraSurface::ice: return {0.7F, 0.3F, 0.7F};
    case ExtraSurface::mud: return {0.9F, 0.65F, 3.5F};
    case ExtraSurface::grip: return {1.0F, 1.6F, 1.0F};
    case ExtraSurface::none: break;
    }
    return otherwise;
}

// Four local anchor points recovered from FUN_00417950, FUN_00408110, and
// FUN_00408230. The original uses these for candidate-face bounds and skid
// emission; their exact visual interpretation as wheel centers is unresolved.
struct OriginalVehicleContactAnchors {
    std::array<std::array<float, 3U>, 4U> local_points{};
    // Exact car +0x7cc model field written by FUN_00408110. Keep this value
    // separately: reconstructing it from local_points[2][0] + center_offset
    // can round away a bit used by the CPU hit response.
    float field_7cc{};
    // Model bounds copied into car +0x7d0 and +0x7d8 by FUN_00408110.
    float longitudinal_field_7d0{}; // car +0x7d0, contact-latch forward scale
    float lateral_field_7d8{};     // car +0x7d8, contact-latch side scale
    // Derived wheelbase: field_7d0 - field_7cc from FUN_00408110 / FUN_00408590 (0x408b39).
    double wheelbase{};
    // field_7dc: longitudinal centre the render position steps back along the
    // forward vector (FUN_0040b9c0, 0x40bada..0x40bb15).
    float center_offset{0.0F};
};

struct CourseTriangleFace {
    std::array<std::int16_t, 3> vertices{};
    std::array<std::int16_t, 3> neighbors{};
    std::int8_t layer{};
    std::uint8_t flags{};
    std::int16_t face_id{};
    float slope_azimuth{};
    float slope_magnitude{};
};

// Course interactive record (28-byte, `AsphaltDuellCourseInteractiveRecord`)
// spawned as an object by FUN_0040f630. record_type 0, 1, 2, 5 -> definition
// 6, 7, 8, 12 -> object kind 10, 11, 12, 13 (MCR-10-RACE-LIFECYCLE.md).
struct CourseHazard {
    std::uint16_t record_type{};
    float x{};
    float y{};
    float z{};
    // Record direction vector (the push direction of type 3 / 4 records).
    float dx{};
    float dy{};
    float dz{};
    // False once the shared object pool evicted this static course object
    // (see fun_course_objects.hpp). Records outside the pool stay active.
    bool pool_active{true};
    // True when the record is a shared-pool object contacted by the unified object
    // pass (FunRearMineWorld::contact_pass, FUN_0040f900). The vehicle pre-pass then
    // skips it so each contact is applied once.
    bool in_object_pass{};
};

// Self-centering yaw snap of FUN_00408590 (0x408982..0x408a50), active when
// steer_target (+0x8a8) and steer_smoothed (+0x894) are both exactly 0.0f:
// quantizes the yaw onto the 1/65536-turn fixed-point grid (dividing by the
// float-pi double 3.141592502593994 first), wraps the input to 16 bits,
// steps toward the nearest 1/32-turn grid point by at most floor(speed *
// 3000 / 120) units, and converts back over [0, 6.283185308] inclusive.
// There is no airborne and no
// speed gate in the original: an airborne post-touchdown car keeps snapping
// (course-4 ramp+booster jump telemetry: -124, -121, -121, -120, -110 units
// per tick, freezing exactly on the grid point), and a non-positive step
// count leaves the quantize+wrap rewrite.
[[nodiscard]] double original_neutral_steer_yaw_snap(double yaw, double speed) noexcept;

// Spatial grid + heightfield + surface-parameter world built from a decoded
// DAT course payload (matching FUN_0044c4c0, FUN_0044cf80, and 0x44d070).
class CourseCollisionWorld {
public:
    CourseCollisionWorld() = default;

    [[nodiscard]] static CourseCollisionWorld from_course_payload(
        const formats::AsphaltDuellCoursePayloadView& payload);

    // Creates a synthetic mesh + heightfield + theme world for deterministic unit tests.
    [[nodiscard]] static CourseCollisionWorld from_triangles(
        std::vector<formats::AsphaltDuellCoursePoint> vertices,
        std::vector<CourseTriangleFace> faces,
        float world_half_extent = 20.0F,
        std::uint32_t course_theme = 0U,
        std::vector<float> height_samples = {},
        std::uint32_t height_grid_dim = 0U,
        std::uint32_t face_grid_dim = 32U);

    // Creates an infinite flat ground plane at z = 0 for isolated unit tests.
    [[nodiscard]] static CourseCollisionWorld flat_plane(
        float half_extent = 10.0F);

    [[nodiscard]] bool empty_geometry() const noexcept {
        return faces_.empty();
    }
    [[nodiscard]] float world_half_extent() const noexcept {
        return world_half_extent_;
    }
    [[nodiscard]] std::uint32_t course_theme() const noexcept {
        return course_theme_;
    }
    [[nodiscard]] std::size_t face_count() const noexcept {
        return faces_.size();
    }
    [[nodiscard]] const std::vector<formats::AsphaltDuellCoursePoint>& vertices()
        const noexcept {
        return vertices_;
    }
    [[nodiscard]] const std::vector<CourseTriangleFace>& faces() const noexcept {
        return faces_;
    }

    // Collects deduplicated candidate face indices overlapping [min_x, max_x] x
    // [min_y, max_y] (capped at 400 per FUN_0044c4c0).
    void collect_faces(float min_x, float min_y, float max_x, float max_y,
                       std::vector<std::uint32_t>& out_face_indices) const;

    // A course of this port. Where two roads cross, every original course lists the faces of
    // the upper road last, and the projectile ground query relies on it. Track Studio keeps
    // no such order, so on its courses shots find their road by height.
    [[nodiscard]] bool track_studio_course() const noexcept { return track_studio_course_; }
    void set_track_studio_course(bool value) noexcept { track_studio_course_ = value; }

    // FUN_00421d70 assigns interactive records to containing faces before
    // the loader copies the controller's type-3/4 list.
    [[nodiscard]] std::optional<std::int8_t> interactive_layer(
        const formats::AsphaltDuellCoursePoint& point) const;

    // Copies one ordered face-grid cell without deduplicating its stored
    // references. FUN_0044c640 feeds this directly to the objective sampler;
    // an overfull cell (>400 references) returns no candidates in the original.
    void collect_face_grid_cell(float x, float y,
                                std::vector<std::uint32_t>& out_face_indices) const;

    // Bilinear heightfield query matching FUN_0044cf80.
    [[nodiscard]] double sample_heightfield(double x, double y) const noexcept;

    [[nodiscard]] OriginalSurfaceParameters surface_params(
        std::int32_t surface_index) const noexcept;

    [[nodiscard]] const std::vector<CourseHazard>& hazards() const noexcept {
        return hazards_;
    }
    void add_hazard(const CourseHazard& hazard) { hazards_.push_back(hazard); }
    void set_hazard_pool_active(std::size_t index, bool active) noexcept {
        if (index < hazards_.size()) hazards_[index].pool_active = active;
    }
    void set_hazard_object_pass(std::size_t index, bool in_pass) noexcept {
        if (index < hazards_.size()) hazards_[index].in_object_pass = in_pass;
    }

private:
    std::vector<CourseHazard> hazards_;
    std::vector<formats::AsphaltDuellCoursePoint> vertices_;
    std::vector<CourseTriangleFace> faces_;
    std::vector<float> height_samples_;
    std::uint32_t height_grid_dim_{};
    float world_half_extent_{10.0F};
    std::uint32_t course_theme_{};
    bool track_studio_course_{};
    std::uint32_t face_grid_dim_{};
    float face_grid_cell_size_{1.0F};
    std::vector<std::vector<std::uint32_t>> face_grid_;
    std::array<OriginalSurfaceParameters, 3U> surface_table_{
        OriginalSurfaceParameters{1.0F, 1.0F, 1.0F},
        OriginalSurfaceParameters{0.8F, 0.5F, 2.0F},
        OriginalSurfaceParameters{0.8F, 0.5F, 2.0F},
    };
};

// Result of the non-ground-following projectile surface query at 0x412190.
// A missing layer means the heightfield fallback did not select a mesh face.
struct OriginalProjectileGround {
    float height{};
    std::optional<std::int8_t> layer;
    bool below_ground{};
    std::optional<std::uint32_t> face_index{};
};

// Triangle containment of the original's two ground queries, with the x87 precision
// each routine uses (MCR-13-LAYERED-TERRAIN.md section 2, D-28). The projectile query
// (FUN_00412190) evaluates its edge cross products in double; the car query
// (FUN_0040a0a0) stores the edge components and the cross product as float.
[[nodiscard]] bool original_projectile_point_in_triangle_2d(
    float px, float py,
    const formats::AsphaltDuellCoursePoint& v0,
    const formats::AsphaltDuellCoursePoint& v1,
    const formats::AsphaltDuellCoursePoint& v2) noexcept;
[[nodiscard]] bool original_car_point_in_triangle_2d(
    float px, float py,
    const formats::AsphaltDuellCoursePoint& v0,
    const formats::AsphaltDuellCoursePoint& v1,
    const formats::AsphaltDuellCoursePoint& v2) noexcept;

[[nodiscard]] OriginalProjectileGround original_projectile_ground(
    const CourseCollisionWorld& world,
    const formats::AsphaltDuellCoursePoint& previous,
    const formats::AsphaltDuellCoursePoint& current);

struct OriginalVehicleParameters {
    double top_speed{1.70};
    double k_drag{0.10};
    double k_roll{0.08};
    double max_lat_accel{8.0};
    float base_accel{8.0F};
    float steer_sensitivity{12.0F};
    float rear_axle_offset{-0.2F};
    float front_axle_offset{0.2F};
    float mass_scale{original_course_mass_scale(0U)};
    float gravity_scale{kOriginalGravityScale};
    float dt_scale{1.0F};
    float wheel_radius{0.03F};
    float bounding_radius{0.135F};
    float aspect_scale{1.5F};
    float barrier_restitution{0.35F};
    float nominal_speed{1.70F};
    std::int32_t armor_units{4};
    int engine_upgrade_level{2};
    int tire_upgrade_level{2};
    int armor_upgrade_level{0};
    std::int32_t max_health{80};
    // Filled from the selected DAT model in the active native drive path.
    // Isolated physics tests may leave it empty and use the retained fallback.
    std::optional<OriginalVehicleContactAnchors> model_contact_anchors;
    // Model-derived local plume emitter (+0x5ec..+0x5f4); absent without model data.
    std::optional<std::array<float, 3U>> low_health_emitter_local;
    // Nitro flame nozzle inputs: base at car +0x5f8 (x from the model extent, z 0.03f) and
    // lateral offsets for nozzles 0 and 1 at +0x7d8 and +0x7d4. Absent without model data.
    std::optional<std::array<float, 3U>> nitro_nozzle_base;
    std::optional<std::array<float, 2U>> nitro_nozzle_lateral;

    // FUN_0040d440 leaves the last solver iterate in +0x730 until initialization.
    double setup_speed{};

    [[nodiscard]] static OriginalVehicleParameters from_model_index(
        std::size_t model_index,
        int engine_upgrade_level = 2,
        int tire_upgrade_level = 2,
        int armor_upgrade_level = 0,
        std::uint32_t course_theme = 0U) noexcept;
};

struct OriginalVehicleInput {
    // Normalized controls matching FUN_0040d2b0:
    // throttle in [-1, 1] (+1 forward, -1 brake/reverse)
    // steering in [-1, 1] (-1 left, +1 right per Asphalt Duell FUN_00447f50 / FUN_00408590)
    float steering{};
    float throttle{};
    std::uint32_t buttons{};
};

// Drive keys to OriginalVehicleInput, with the poll arithmetic of FUN_00447f50
// (0x447fa7..0x44800f): steering = right - left and throttle = up - down, each key
// contributing +-1 (the stored key value 100 is the full-scale byte). Opposite keys
// cancel to 0. Driver 0 default bindings (0x42a000..0x42a0a0): action 0 RIGHT (0xCD),
// action 1 UP (0xC8), action 2 LEFT (0xCB), action 3 DOWN (0xD0); DOWN is brake or reverse.
[[nodiscard]] inline OriginalVehicleInput original_input_from_drive_keys(
    bool left, bool right, bool up, bool down) noexcept {
    const float steering = (right ? 1.0F : 0.0F) - (left ? 1.0F : 0.0F);
    const float throttle = (up ? 1.0F : 0.0F) - (down ? 1.0F : 0.0F);
    return {steering, throttle, 0U};
}

struct SkidMarkSegment {
    double x0{};
    double y0{};
    double z0{};
    double x1{};
    double y1{};
    double z1{};
    std::int16_t lifetime{2400};
    std::uint8_t wheel_index{};
    bool dash_on{true};
    // Renderer bookkeeping only; excluded from simulation replay digests.
    std::uint64_t render_sequence{};
    // Captured at the physics tick that emitted this line, so the renderer can
    // preserve per-raster-record aging when several fixed steps share a frame.
    std::uint64_t created_tick{};
    std::int32_t surface_material{};
    // The shared pool holds four independent wheel trails per driver.
    std::uint8_t participant_index{};
};

// One drift-smoke / off-road-dust puff record (FUN_00413060 slot, 0x18 bytes in
// the original): position floats at +0x00..+0x0c, lifetime short at +0x0c,
// sequence int16 at +0x0e, layer byte at +0x10, direction bytes at +0x11/+0x12
// (from the unit planar velocity, FUN_0040b870) and kind byte at +0x16.
// Default lifetime is -1 (inactive slot).
struct OriginalSmokePuff {
    double x{};
    double y{};
    double z{};
    std::int16_t lifetime{-1};
    std::uint8_t layer{};
    float dir_x{};
    float dir_y{};
    std::uint8_t kind{1U};
    std::uint16_t sequence{};
    // Renderer bookkeeping only; excluded from simulation replay digests.
    std::uint64_t created_tick{};
};

// Pinned AsphaltDuell.exe drift-smoke / dust pool (FUN_0040b460 emission,
// FUN_00412f50 init, FUN_00413060 ring writer, FUN_00413220 aging, FUN_00413320
// reader): 12 slots per wheel, one pool per driver, with a single shared 3-phase
// cursor gate (owner +0x62d4 initialized to 2; cycles 1,0,2 and the per-wheel
// cursors advance only when it is zero), so all four wheels emit one new slot
// every 3rd qualifying tick. Aging decrements each lifetime once per tick.
// A green-start replay omits the countdown: sim tick 0 is coordinator tick 360,
// so 359 gate steps precede it.
inline constexpr std::int16_t kOriginalSmokeStepsBeforeGreen = 359;

class OriginalSmokePool {
public:
    static constexpr std::size_t kWheelCount = 4U;
    static constexpr std::size_t kEmitterCount = 80U;
    static constexpr std::size_t kSlotsPerWheel = 12U;
    static constexpr std::int16_t kPuffLifetime = 12;

    // Versus starts its first numbered tick after one neutral update.
    void start_versus(std::size_t participants) noexcept;
    void reserve_participant_emitters(std::size_t participant_count) noexcept;
    [[nodiscard]] std::optional<std::size_t> allocate_dynamic();
    void emit(std::size_t wheel, const OriginalSmokePuff& puff);
    // The Fun driver has already aged the pool when it publishes a trail.
    // Versus ages it after the projectile pass, as at 0x420618.
    void emit_projectile(std::size_t emitter, const OriginalSmokePuff& puff);
    // FUN_00413220: age every slot once.
    void step_lifetimes(std::int16_t elapsed_ticks = 1);
    void clear() noexcept;

    [[nodiscard]] const OriginalSmokePuff* puff(std::size_t wheel, std::size_t slot) const noexcept;
    [[nodiscard]] std::vector<OriginalSmokePuff> alive_puffs() const;
    // FUN_00413320: returns alive puffs for `wheel` ordered newest-to-oldest
    // from the ring cursor, stopping at the first dead slot (max 12).
    [[nodiscard]] std::vector<OriginalSmokePuff> wheel_trail_puffs(std::size_t wheel) const;
    // FUN_00413220 uses one live-puff divisor across all active emitters.
    [[nodiscard]] std::array<std::optional<std::array<float, 3U>>, kEmitterCount>
    scene_sort_positions() const noexcept;
    [[nodiscard]] std::uint64_t generation() const noexcept { return generation_; }
    [[nodiscard]] std::uint32_t cursor_gate() const noexcept { return cursor_gate_; }
    [[nodiscard]] std::size_t reserved_emitters() const noexcept { return reserved_emitters_; }

private:
    std::array<std::array<OriginalSmokePuff, kSlotsPerWheel>, kEmitterCount> slots_{};
    // FUN_00413060 per-wheel ring cursors (+0x120), active flags (+0x134),
    // monotonic sequence counters (+0x138), and shared owner +0x62d4 gate.
    // FUN_00412f50 writes 2. V14 records (-g) mod 3 after coordinator tick g.
    // start_versus supplies the inferred pre-tick value 1. Standalone
    // replays keep their own starting phase and countdown convention.
    std::array<std::size_t, kEmitterCount> cursors_{};
    std::array<std::uint16_t, kEmitterCount> sequences_{};
    std::array<bool, kEmitterCount> active_{};
    std::uint32_t cursor_gate_{0U};
    bool age_after_projectiles_{};
    std::size_t reserved_emitters_{kWheelCount};
    std::uint64_t generation_{};
};

class SkidMarkPool {
public:
    void add_segment(const SkidMarkSegment& segment);
    void step_lifetimes(std::int16_t elapsed_ticks = 1);
    void clear() noexcept;
    // Renderer event queue, separate from the bounded replay-visible segment
    // history. Taking it does not alter simulation state or replay digests.
    [[nodiscard]] std::vector<SkidMarkSegment> take_emitted_segments() noexcept;

    [[nodiscard]] const std::vector<SkidMarkSegment>& segments() const noexcept {
        return segments_;
    }
    [[nodiscard]] std::uint32_t rng_state() const noexcept {
        return rng_state_;
    }
    [[nodiscard]] std::uint64_t render_generation() const noexcept {
        return render_generation_;
    }

private:
    std::vector<SkidMarkSegment> segments_;
    std::vector<SkidMarkSegment> pending_segments_;
    // Native-only deterministic stream; the original skid pool uses the shared
    // DAT_00470c4c stream and draws from other engine subsystems as well.
    std::uint32_t rng_state_{0x13579BDFU};
    std::uint64_t next_render_sequence_{};
    std::uint64_t render_generation_{};
};

enum class GroundContactState : std::uint8_t {
    airborne = 0,
    landing = 1,
    on_ground = 2,
};

// Opposing edges can cancel exactly at 0x409a76. Keep the last finite
// coordinates for presentation and model the two unordered x87 states
// explicitly until FUN_0040ab00 restores a position.
enum class BarrierPose : std::uint8_t { valid, undefined_xy, undefined_ground };

enum class OriginalRaceMode : std::uint8_t {
    time_trial,
};

// The pinned selector-3 initializer seeds its sole participant from slot 1.
// A bounded C2 run targeting Zeitfahren reached that branch; the menu-event
// edge and post-seed state were not captured. Other modes need explicit rules.
[[nodiscard]] constexpr std::optional<std::size_t>
original_player_start_slot(OriginalRaceMode mode) noexcept {
    switch (mode) {
    case OriginalRaceMode::time_trial:
        return 1U;
    }
    return std::nullopt;
}

using OriginalVehicleRotation = std::array<std::array<float, 4U>, 3U>;

struct OriginalVehicleState {
    // Original temporary electronics mask and counters; inactive by default.
    FunEmpState emp{};
    // 64-bit world pose & velocity (+0x6f8..+0x788)
    double pos_x{};
    double pos_y{};
    double pos_z{};
    double vel_x{};
    double vel_y{};
    double vel_z{};
    double speed{};
    // True when the full-grip branch stored a negative signed +0x730 this tick
    // (FUN_00408590 0x408ecc); `speed` stays the magnitude. Not in the digest.
    bool speed_negative{};
    double forward_x{1.0};
    double forward_y{};
    double forward_z{};
    double yaw{};
    double pitch{};
    double roll{};
    // +0x56c is built by movement. Later contact can change +0x770 (yaw)
    // without rebuilding the matrix before the action pass.
    std::optional<OriginalVehicleRotation> movement_rotation;
    // FUN_00408110 stores the rear probe separately from the start extent.
    std::optional<float> rear_probe_offset; // +0x808, signed
    // The vector stored at car +0x798 by FUN_0040c850 (called at 0x409537).
    // It is refreshed at the movement boundary and retained through contact.
    std::array<float, 3U> original_contact_up{0.0F, 0.0F, 1.0F};
    bool original_contact_up_valid{};
    double ground_z{};
    // Original plume source sampled after movement, before ground/contact correction.
    std::optional<std::array<float, 3U>> low_health_emitter_source;
    // Nitro flame nozzle inputs copied from the model parameters at each movement boundary.
    std::optional<std::array<float, 3U>> nitro_nozzle_base;
    std::optional<std::array<float, 2U>> nitro_nozzle_lateral;
    std::array<std::array<float, 3U>, 24U> low_health_emitter_history{};
    std::uint8_t low_health_emitter_history_size{};
    FunLowHealthLatch low_health{};

    // Once per fixed update after damage and destruction, even while inactive.
    void step_damage_smoke(std::uint32_t* cosmetic_rng, FunCosmeticObserver observer = {}) noexcept {
        low_health.tick(current_health, car_active, cosmetic_rng,
                        static_cast<std::uint8_t>(current_layer), observer);
    }

    // Visual & control state
    float visual_steer_angle{};
    float wheel_spin{};
    float ctrl_steer{};          // +0x894 smoothed steering (latched only when
                                 // grounded; blended during oil recovery)
    float ctrl_steer_target{};   // +0x8a8 steering target (latched every 6-tick
                                 // call of FUN_0040d2b0 regardless of contact;
                                 // gates the neutral-steer yaw snap at
                                 // 0x408982 and drives visual_steer at
                                 // 0x408b16)
    float ctrl_throttle{};
    float ctrl_throttle_target{}; // +0xb78, latched before smoothing
    std::uint32_t ctrl_buttons_target{}; // +0xb84, unmodified poll
    std::uint32_t ctrl_buttons{};        // +0x89c, cleared by the finish lock
    std::uint32_t previous_action_buttons{}; // +0x8a0, last completed action pass
    float lat_accel{};
    float slip_ratio{};
    float signed_speed{};
    float speed_2d{};

    // Contact, slope & grip state
    GroundContactState contact_state{GroundContactState::on_ground};
    std::uint8_t airborne_flag{};
    std::uint8_t grip_state{1U};
    std::uint8_t throttle_dir{};
    std::uint8_t wall_drag_active{};
    float barrier_seconds{};       // +0x8f8 consecutive barrier response time
    float barrier_longitudinal{};  // +0x8fc last composite response along heading
    std::uint8_t skidmark_active{};
    std::array<std::uint8_t, 4U> wheel_skid_active{1U, 1U, 1U, 1U};

    float airborne_pitch_rate{};
    float target_pitch{};
    float target_roll{};
    float slope_magnitude{};
    float slope_azimuth{};
    std::int32_t surface_material{};
    std::int32_t surface_index{};
    // The current support can disappear over the heightfield. The original
    // +0xb60 still holds the last selected face for recovery (0x40acdd).
    std::int32_t face_id{-1};
    std::int32_t last_face_id{-1};
    [[nodiscard]] std::int32_t published_face_id() const noexcept {
        return face_id < 0 ? last_face_id : face_id;
    }
    std::uint8_t face_flags{};
    double prev_ground_z{};
    std::int32_t current_layer{};

    // Health, active & hazard timers (FUN_0040d440 / FUN_00408590 / FUN_0040d380).
    std::int32_t max_health{80};
    std::int32_t current_health{80};
    // Original vehicle +0x9ec; writers are only partially reconstructed.
    bool fun_self_damage_penalty{};
    // Transient notification: physics wrote this participant as damage source.
    bool fun_self_source_this_tick{};
    // Original `+0xaa4` (participant index) and the last accepted hit cause
    // `+0xa0c` with its 40-tick window `+0xb0c` (see fun_damage.hpp). The
    // window advances before the active check, including the respawn tick.
    std::int32_t fun_self_index{};
    std::int32_t fun_last_damage_source{-1};
    std::int32_t fun_recent_damage_ticks{};
    // Position of a blocked Fun damage request during this update.
    std::optional<std::array<float, 2U>> fun_shield_block_position;
    // Garage Ram-Booster as the collision source flag (+0xb08), set from the
    // loadout by fun_loadout.hpp. Consumed ONLY by the car-to-car routine
    // (resolve_vehicle_collision via CombatScenario). step_original_vehicle and
    // the other physics steps never read it. Solo sessions never call the
    // collision routine, so the flag is inert there. See
    // MCR-13-CAR-COLLISION-RAM-BOOSTER.md (reachability in the Fun race unverified).
    bool fun_ram_booster_source{};
    bool car_active{true};
    BarrierPose barrier_pose{BarrierPose::valid};
    std::int32_t respawn_timer{};
    std::int32_t booster_timer{};
    float booster_accel{};
    // `+0x888`: type-5 hazard spin flag (the QA shim labels it
    // "oil_spin_active"; the semantics are the FUN_0040efd0 spin, not oil).
    std::uint8_t oil_spin_active{};
    // `+0x88c`: the forced steering value shared by the type-5 spin block
    // (0x408803..0x408866, +/-1) and the theme-9 off-road block
    // (0x408947..0x408964, a small signed kick). Both writers store the same
    // original field, so the native keeps one value.
    float oil_spin_dir{};
    // `+0x890`: timer for the theme-9 off-road periodic effect
    // (0x4088f2/0x40896a); the QA shim's "oil_spin_timer" label is the same
    // original field.
    std::int32_t oil_spin_timer{};

    // Timers & transformed four-point contact/skid anchors (+0x8c4).
    std::int32_t recovery_timer{};
    // `+0x7a8`: cooldown armed by a type-2 hazard hit (24 ticks); not in the digest.
    std::int32_t hazard_cooldown{};
    // `+0xa08` (FUN_0040b460 0x40b4dc..0x40b56e): while grounded and on a face
    // with flag 1 (off-road), this counter is armed with `(120 * 60) / 100 = 72`
    // and emits off-road dust (kinds 2/4/5 selected by course theme `+0xa10`)
    // while skipping kind-1 drift smoke and skid marks until it counts down.
    // Not in the replay digest.
    std::int32_t smoke_suppress_ticks{};
    // `+0x888` / `+0x889` / `+0x88c`: spin state set by a type-5 hazard record
    // (FUN_0040efd0), its previous-tick copy and the forced steering direction.
    // Not in the digest.
    bool spin_active{};
    // `+0x7a6` / `+0x7a7`: glue flag set by a type-1 hazard record (FUN_0040fcd0
    // kind 11) and its previous-tick copy. Not in the digest.
    bool glue_active{};
    // `+0xad3` finish lock mirrored from the Time Trial session for the drag block's
    // post-finish brake term (0x408ce5); not in the digest.
    bool finish_lock{};
    // `+0xa54` push counter and `+0xa48..+0xa50` push vector set by a type-3/4 booster
    // record (FUN_00408470 -> FUN_0040e480); not in the digest.
    std::int32_t push_ticks{};
    std::array<float, 3U> push_vec{};
    // FUN_0040cf60 publishes the best non-owner contact from a nonzero-mode
    // object at +0xa39/+0xa3c/+0xa40/+0xa44. The CPU consumes the latch in
    // FUN_00403870. These are kept separate from the shared +0xa38 action ack.
    bool original_contact_latched{};
    float original_contact_side{};
    float original_contact_along{};
    std::int32_t original_contact_mode{};
    bool glue_prev{};
    bool spin_prev{};
    double recovery_alpha{};
    std::array<std::array<double, 3U>, 4U> wheel_positions{};
    std::array<std::array<double, 3U>, 4U> prev_wheel_positions{};
    // True once the physics step has published the original contact anchors.
    bool wheel_positions_valid{};

    // FUN_0040d380 (0x40d3e0..400) leaves the input latch intact.
    void clear_destroyed_effects() noexcept {
        booster_timer = 0;
        booster_accel = 0.0F;
        recovery_timer = 0;
        skidmark_active = 0;
        push_ticks = 0;
        emp.mask = 0;
    }

    // FUN_0040d190. Sine, planar projection and their product each
    // spill to a DWORD. The final addition goes directly to a QWORD.
    void launch_vertical(float impulse) noexcept {
        const float sine = static_cast<float>(dmath::sin(pitch));
        const float forward = static_cast<float>(forward_x * vel_x + forward_y * vel_y);
        const float vertical = forward * sine;
        vel_z = static_cast<double>(vertical) + impulse;
    }

    // Shared FUN_0040ab00 prefix, 0x40ab19..0x40ab96. The last input
    // poll and damage clock survive, but +0x7a4 is cleared at 0x40ab78.
    // The caller supplies the mode-specific placement and vertical lift.
    void reactivate(std::int32_t health) noexcept {
        current_health = health;
        low_health.clear();
        fun_last_damage_source = -1;
        fun_self_damage_penalty = false;
        vel_x = vel_y = vel_z = speed = 0.0;
        speed_2d = signed_speed = 0.0F;
        pitch = roll = 0.0;
        emp.mask = 0U;
        push_ticks = smoke_suppress_ticks = 0;
        skidmark_active = 0U;
        throttle_dir = 0U;
        barrier_pose = BarrierPose::valid;
        car_active = true;
    }

    // Telemetry / diagnostics
    double lateral_threshold{}; // +0x860 used by the grip branch, outside the replay digest
    bool barrier_collided_this_tick{};
    bool barrier_sound_this_tick{};
    std::uint8_t barrier_sound_level{}; // volume byte, 0x409db2..0x409dd5
    std::int32_t barrier_sound_cooldown{}; // +0xab8, decremented before collision
    std::array<audio::SoundId, 8U> hazard_sounds_this_tick{};
    std::size_t hazard_sound_count{};
    // Visual-only collision output, separate from the verified response.
    bool collision_spark_this_tick{};
    std::array<float, 3U> collision_spark_position{};
    std::int32_t collision_spark_cooldown{};
    // Approximation: the original uses its shared process RNG, which is not
    // yet synchronized across all native subsystems.
    std::uint32_t collision_spark_rng{1U};
    std::uint64_t tick{};
};

[[nodiscard]] OriginalVehicleState canonical_a1_initial_state() noexcept;

// Reproduces the bounded course-slot/model-bound part of the original race
// initializer: FUN_0040c100 copies the slot pose, then FUN_0040d440 subtracts
// the model's +0x80c half-extent along the yaw vector. The extent is derived
// from the model's second-coordinate bounds as in FUN_00417950/FUN_00408110.
// The helper also seeds native ground/contact/grip fields for simulation;
// those startup policy values have not been observed in original runtime data.
[[nodiscard]] float original_model_start_half_extent(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept;
// FUN_00408110 stores the scaled midpoint of the same recentered Y bounds at
// driver +0x7dc. This camera anchor scalar is model data, not a raster scale.
[[nodiscard]] float original_model_start_camera_center(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept;
// Sets the barrier ellipse from the selected model like FUN_00408110: radius
// `+0x7e0 = halfwidth * scale`, stretch `+0x7e4 = radius / (halflength * scale)`.
// Verified against an original wall hit (course 0, model row 2): hit tick,
// post-bounce velocity and damage match. The fixed 0.135/1.5 defaults are
// fallbacks for model-less unit tests only.
// The same routine sets the wheel-spin radius `+0x7e8` from the model header,
// so this also sets `wheel_radius` (default 0.03 is the pre-load value).
bool apply_original_model_collision_ellipse(
    OriginalVehicleParameters& params,
    const formats::AsphaltDuellMeshPayloadView& model) noexcept;
[[nodiscard]] std::optional<OriginalVehicleContactAnchors>
original_model_contact_anchors(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept;
[[nodiscard]] OriginalVehicleState make_original_vehicle_start_state(
    const formats::AsphaltDuellCourseStartSlot& slot,
    const formats::AsphaltDuellMeshPayloadView& model) noexcept;
[[nodiscard]] std::optional<OriginalVehicleState>
make_original_race_start_state(
    const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& model,
    OriginalRaceMode mode) noexcept;

// Applies FUN_00408230's Rz(yaw) * Ry(-pitch) * Rx(roll), 0.7 scale, and
// driver-origin translation to the four model-local anchors.
[[nodiscard]] std::array<std::array<double, 3U>, 4U>
transform_original_vehicle_contact_anchors(
    const OriginalVehicleState& state,
    const OriginalVehicleContactAnchors& anchors) noexcept;

// Car orientation matrix (+0x56c, row-major 3x4): zero fill with 1.0f diagonal stores
// (FUN_004250e0, inferred identity), then the roll, -pitch and yaw rotations. Column 3 is the
// render origin offset, not the position.
[[nodiscard]] OriginalVehicleRotation original_vehicle_rotation_matrix(
    double yaw, double pitch, double roll) noexcept;
[[nodiscard]] inline OriginalVehicleRotation original_vehicle_rotation_matrix(
    const OriginalVehicleState& state) noexcept {
    return original_vehicle_rotation_matrix(state.yaw, state.pitch, state.roll);
}

// The action and scene passes read +0x56c even if contact has since
// changed the angles. A newly initialized state may precede movement.
[[nodiscard]] inline OriginalVehicleRotation original_movement_rotation(
    const OriginalVehicleState& state) noexcept {
    return state.movement_rotation ? *state.movement_rotation
                                   : original_vehicle_rotation_matrix(state);
}

// FUN_0040c8a0. Forward and rear checkpoint probes (+0x720..+0x72c).
[[nodiscard]] std::array<std::array<float, 2>, 2> original_vehicle_probes(
    const OriginalVehicleState& car, float front_extent) noexcept;

// FUN_00408590 0x4094c3..0x409508: transformed plume history source.
// state is the pose at the movement boundary, before subsequent contact.
[[nodiscard]] std::array<float, 3U> original_low_health_emitter_source(
    const OriginalVehicleState& state, const std::array<float, 3U>& local) noexcept;

// FUN_00407a70 transforms a local effect with the movement rotation.
// An inactive car retains the previous render origin at +0xb68.
[[nodiscard]] std::array<float, 3U> original_attached_effect_position(
    const OriginalVehicleState& state, float center_offset,
    const std::array<float, 3U>& local,
    const std::array<double, 3>* previous_render_anchor = nullptr) noexcept;

// Record one movement-boundary source when model data is available.
void record_original_low_health_emitter(OriginalVehicleState& state,
                                        const OriginalVehicleParameters& params) noexcept;

// FUN_0040efd0 (0x40efd0) as reached from the record-5 course object (key 13, case 6 at
// 0x4100ba): on the first overlapping tick the oil sound is queued and the spin direction is
// chosen from the smoothed steering (parity of ftol(forward.x * 65536) when it is zero); the
// spin flag is then re-asserted. Shared by the vehicle pre-pass and the object pass.
void apply_course_oil_spin_contact(OriginalVehicleState& state) noexcept;

// FUN_0040b9c0 (0x40b9d2..0x40bad9): visual body roll offset from signed
// lateral acceleration (+0xb88), clamped to [-0.3, +0.3] rad and zeroed
// during spinout (+0x888 != 0).
[[nodiscard]] float original_vehicle_visual_drift_roll(
    const OriginalVehicleState& state) noexcept;

// FUN_0040b460 (0x40b474..0x40b4c7, 0x40b533..0x40b539): maps course theme
// (+0xa10 = course[+0x3f6c]) to off-road dust kind {2, 4, 2, 2, 2, 2, 2, 2, 2, 5}.
[[nodiscard]] std::uint8_t original_offroad_dust_kind_for_theme(
    std::uint32_t course_theme) noexcept;

// FUN_00413060 (0x4130f3..0x413158): computes initial puff lifetime
// `(effective_pct * 24) / 100`, falling back to kind default {100, 50, 70, 50, 70, 70}
// when `life_pct == 0`.
[[nodiscard]] std::int16_t original_smoke_initial_lifetime(
    std::uint8_t kind, std::int32_t life_pct) noexcept;

// The coordinator still tests road barriers for an inactive Fun vehicle,
// using the last active wheel anchors; this does not run vehicle dynamics.
bool step_inactive_original_barriers(
    OriginalVehicleState& state, const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world, std::uint8_t* fun_protection = nullptr) noexcept;

// FUN_0040d2b0 also receives human polls while a driver is inactive.
void latch_original_vehicle_controls(OriginalVehicleState& state,
                                     OriginalVehicleInput requested_input) noexcept;

// FUN_00408470 clears the three applied controls after polling. Targets survive.
void apply_original_finish_lock(OriginalVehicleState& state) noexcept;

// Motion phase of one 120 Hz tick (FUN_00408470 gate with FUN_00408590 dynamics,
// the booster arming pass and FUN_00408230 anchors). FUN_004201b0 runs this for
// every car before the car-to-car pass, so a multi-car tick must call it for all
// cars, then resolve the pairs, then call step_original_vehicle_contact for all cars.
enum class ControlPoll : std::uint8_t { local, every_tick, delivered };

[[nodiscard]] constexpr bool sample_controls(ControlPoll poll, std::uint64_t tick) noexcept {
    return poll == ControlPoll::every_tick || (poll == ControlPoll::local && tick % 6U == 0U);
}

bool step_original_vehicle_motion(OriginalVehicleState &state, OriginalVehicleInput requested_input,
                                  const OriginalVehicleParameters &params,
                                  const CourseCollisionWorld &world, ControlPoll poll,
                                  std::uint8_t *fun_protection = nullptr) noexcept;

inline bool step_original_vehicle_motion(OriginalVehicleState &state,
                                         OriginalVehicleInput requested_input,
                                         const OriginalVehicleParameters &params,
                                         const CourseCollisionWorld &world,
                                         bool latch_input_every_6_ticks = false,
                                         std::uint8_t *fun_protection = nullptr) noexcept {
    return step_original_vehicle_motion(
        state, requested_input, params, world,
        latch_input_every_6_ticks ? ControlPoll::local : ControlPoll::every_tick, fun_protection);
}

enum class WheelEffects { immediate, deferred };

// FUN_0040b460. Versus defers wheel emissions until after destruction.
void emit_original_wheel_effects(
    OriginalVehicleState& state, const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks, OriginalSmokePool* smoke_pool,
    std::size_t emitter_base, std::uint64_t tick) noexcept;

// Contact phase of one tick (FUN_0040a0a0 3D ground contact, FUN_00409650
// barrier/edge collision, FUN_0040b460 skid marks, and the object pass). Runs
// after step_original_vehicle_motion and after the car-to-car pass of the same tick.
void step_original_vehicle_contact(
    OriginalVehicleState& state,
    const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks = nullptr,
    OriginalSmokePool* smoke_pool = nullptr,
    std::uint8_t* fun_protection = nullptr,
    std::size_t emitter_base = 0,
    WheelEffects wheels = WheelEffects::immediate) noexcept;

// Executes one 120 Hz tick following the FUN_004201b0 sequence for a single car
// (motion, then contact). Multi-car ticks must use the two phases above so the
// car-to-car pass runs between them:
// 1. FUN_00408590 dynamics (ICR full-grip vs 1.3x sliding, slope drive, drag, gravity)
// 2. FUN_0040a0a0 3D ground contact, slope pitch/roll, takeoff & landing
// 3. FUN_00409650 barrier/edge collision (neighbor < 0 on same layer)
// 4. FUN_0040b460 4-wheel skid-mark emission
bool step_original_vehicle(
    OriginalVehicleState& state,
    OriginalVehicleInput requested_input,
    const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks = nullptr,
    OriginalSmokePool* smoke_pool = nullptr,
    bool latch_input_every_6_ticks = false,
    std::uint8_t* fun_protection = nullptr) noexcept;

} // namespace mcr::simulation

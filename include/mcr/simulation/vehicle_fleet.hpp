#pragma once

#include "mcr/simulation/binding.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// Values read by the decision routine on the observed course-0 Versus path.
// No vehicle pointers, script storage or next-tick state escape through this API.
struct RaceObservation {
    std::int32_t tick; // -1 is the coordinator initialization call
    std::uint8_t driver;
    bool refresh;
    bool active;
    double forward_x;
    std::int32_t checkpoint;
};

struct RaceCommandSource {
    virtual ~RaceCommandSource() = default;
    virtual OriginalVehicleInput command(RaceObservation observation) = 0;
};

struct RaceDriverSetup {
    OriginalVehicleState car;
    OriginalVehicleParameters parameters;
    FunCollisionInputs collision;
    TimeTrialConfig route;
    bool computer_controlled{};
    FunRefillState inventory{};
    std::optional<OriginalCpuParameters> controller{};
    CpuRouteMemory previous_route{};
    std::array<double, 3> previous_render_anchor{};
    std::size_t model{}, paint{};
    DestructionGroups debris_groups{true, true, true}; // model 0 in synthetic grids
    std::int32_t rear_id{-1}, extra_id{-1};
    std::array<std::int32_t, 3> front_ids{-1, -1, -1};
};

// Initializes the car from its own slot and model, independently of
// any lap or checkpoint rules.
[[nodiscard]] RaceDriverSetup
make_fleet_vehicle(const formats::AsphaltDuellCoursePayloadView &course,
                   const formats::AsphaltDuellMeshPayloadView &mesh, std::size_t slot,
                   std::size_t model, std::size_t paint, OriginalVehicleParameters parameters);

// Per-car entries at +980, +9a4 and +9c8, indexed by event number.
struct VersusPickupEvent {
    std::uint32_t count{}, combo{};
    std::int32_t timer{-1};
    // 0x40eb50 branches on vehicle +0xaec. Only the circuit path
    // (+0xaec == -1) updates +0x980. Fun still shows the event.
    void collect(std::optional<FunMode> arena = std::nullopt) noexcept {
        if (!arena)
            ++count;
        const bool stack = !arena || *arena == FunMode::deathmatch;
        combo = stack && timer > 0 ? combo + 1 : 1;
        timer = 180; // 3 * 120 / 2
    }
};

struct RaceRequest {
    OriginalVehicleInput input{};
    RaceCommandSource *source{}; // null uses the supplied input directly
    bool clear_contact{};        // recorded +0xa39 effect on a computer refresh
    bool network{};              // a human with a four-tick command bundle
    bool retire{};
    bool retain_controls{}; // leave the last latched controls to decay during this window
};

// One storage owner for the participants, equipment and world objects.
// Both coordinators step the same motion, collision and contact passes.
// Only the derived coordinator knows when to respawn, score and finish.
class VehicleFleet {
  public:
    VehicleFleet(const VehicleFleet &) = delete;

    [[nodiscard]] const FunRefillWorld &pickups() const noexcept { return pickups_; }
    [[nodiscard]] const FunRefillWorld::Collected &collected() const noexcept { return collected_; }
    [[nodiscard]] const VersusPickupEvent &pickup_event(std::size_t i, bool repair) const {
        return actions_.at(i).events[repair];
    }
    [[nodiscard]] const VersusPickupEvent &attack_bonus(std::size_t i) const {
        return actions_.at(i).attack;
    }
    [[nodiscard]] const VersusPickupEvent &lapping_bonus(std::size_t i) const {
        return actions_.at(i).lapping;
    }
    [[nodiscard]] std::span<const CombatCueEvent> cues() const noexcept { return cues_.events(); }
    // The course raster determines which skid samples use a random lifetime.
    // Run that consumer in driver order before the low-health particle draws.
    using SkidEmitter = std::function<void(const SkidMarkSegment &, std::uint32_t &)>;
    [[nodiscard]] std::uint32_t cosmetic_state() const noexcept { return cosmetics_->state_value(); }
    // Offline publication follows rendering. Network peers publish at tick boundaries.
    void publish_render_anchors() noexcept;
    [[nodiscard]] const auto &render_anchor(std::size_t i) const { return render_anchors_.at(i); }
    [[nodiscard]] std::int32_t last_lap_timer(std::size_t i) const {
        return actions_.at(i).last_lap;
    }
    [[nodiscard]] std::size_t size() const noexcept { return cars_.size(); }
    [[nodiscard]] std::size_t model(std::size_t i) const { return models_.at(i); }
    [[nodiscard]] std::size_t paint(std::size_t i) const { return paints_.at(i); }
    [[nodiscard]] auto front_ids(std::size_t i) const { return actions_.at(i).front_ids; }
    [[nodiscard]] auto rear_id(std::size_t i) const { return actions_.at(i).rear_id; }
    [[nodiscard]] auto extra_id(std::size_t i) const { return actions_.at(i).extra_id; }
    [[nodiscard]] const FunRefillState &inventory(std::size_t i) const { return inventory_.at(i); }
    [[nodiscard]] const FunFrontProjectileWorld &projectiles() const {
        return combat_.front().world();
    }
    [[nodiscard]] std::span<const FunProjectileImpactEffect> impacts() const {
        return impacts_.effects();
    }
    [[nodiscard]] std::span<const render::DestructionParticle> debris(std::size_t i) const {
        return debris_.at(i);
    }
    [[nodiscard]] const FunRearMineWorld &rear_world() const noexcept { return rear_; }
    [[nodiscard]] const FunRearMineWorld::Update &rear_update() const noexcept {
        return rear_update_;
    }
    [[nodiscard]] std::int32_t tick() const noexcept { return tick_; }
    // Drop this tick's one-shot sounds and sparks. A tick shown on a guess
    // stays silent: the real one plays them.
    void silence() noexcept;
    // Where a car stands. A guess that turned out wrong is shown gliding to
    // the right place: move the cars, draw, and put them back exactly.
    struct Pose {
        double x{}, y{}, z{}, yaw{}, forward_x{}, forward_y{};
    };
    [[nodiscard]] Pose pose(std::size_t i) const;
    void place(std::size_t i, const Pose &pose);
    [[nodiscard]] const OriginalVehicleState &car(std::size_t i) const { return cars_.at(i); }
    [[nodiscard]] const OriginalVehicleParameters &parameters(std::size_t i) const {
        return parameters_.at(i);
    }
    [[nodiscard]] float half_extent(std::size_t i) const { return half_extents_.at(i); }

  protected:
    VehicleFleet(const CourseCollisionWorld &world, std::span<const RaceDriverSetup> grid,
                 FunCosmeticRng *cosmetics);
    ~VehicleFleet() = default;
    // Both fleets were built from the same grid. Every value is copied;
    // pointers keep addressing this fleet's own course, streams and cars.
    VehicleFleet &operator=(const VehicleFleet &) = default;
    void adopt_streams(const VehicleFleet &other);
    void place_course_objects();
    [[nodiscard]] std::array<formats::AsphaltDuellCoursePoint, 8> positions() const;
    [[nodiscard]] FunVehicleCollisionReport move_and_interact(OriginalSmokePool *smoke,
                                                              FunModeSession *fun = nullptr,
                                                              FunFlagWorld *flags = nullptr);
    void advance_effects(SkidMarkPool *marks, OriginalSmokePool *smoke,
                         const SkidEmitter &emit_skid);
    void update_equipment(OriginalSmokePool *smoke, FunModeSession *fun, FunFlagWorld *flags);

    std::array<float, 8> half_extents_{};
    std::array<bool, 8> computers_{};
    CourseCollisionWorld world_; // hazard ownership is local to the session
    std::vector<std::size_t> models_, paints_;
    std::vector<FunParticipantFrontCombat> combat_;
    struct Actions {
        std::int32_t rear_id{-1}, extra_id{-1};
        bool rear_ack{};
        bool lap_refill_sound{};
        std::array<VersusPickupEvent, 2> events{};
        VersusPickupEvent attack{};
        VersusPickupEvent lapping{}; // car+0x988/+0x9ac/+0x9d0 (event 2)
        std::int32_t last_lap{-1}; // car+0x9e0
        std::array<std::int32_t, 3> front_ids{};
    };
    std::array<Actions, 8> actions_{};
    FunCosmeticRng local_cosmetics_;
    Binding<FunCosmeticRng> cosmetics_;
    FunProjectileImpactEffects impacts_;
    std::vector<std::vector<render::DestructionParticle>> debris_;
    std::array<std::array<double, 3>, 8> render_anchors_{};
    CombatCueLog cues_;
    FunRearMineWorld rear_;
    FunRefillWorld pickups_;
    FunRefillWorld::Collected collected_;
    FunCourseObjectRegistry course_objects_;
    bool objects_initialized_{};
    FunRearMineWorld::Update rear_update_;
    Wired<std::vector<RearContactTarget>> rear_targets_;
    std::int32_t tick_{-1};
    FunCombatAttribution attribution_;
    std::vector<OriginalVehicleState> cars_;
    std::vector<OriginalVehicleParameters> parameters_;
    std::vector<FunRefillState> inventory_;
    Wired<std::vector<FunVehicleUpdate>> updates_;
};

} // namespace mcr::simulation

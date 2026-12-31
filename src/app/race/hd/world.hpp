#pragma once

#include "effect_lights.hpp"
#include "models.hpp"
#include "race/scene/drive.hpp"

#include "mcr/hd/art_store.hpp"
#include "mcr/hd/lighting.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mcr::app::race {

// The race world of one camera, drawn from the same state and in the same
// order as RaceCompositor and the scanline pass, but as pictures of any size.
class RaceWorld {
  public:
    RaceWorld(DriveScene &drive, hd::ArtStore &art);
    ~RaceWorld();
    RaceWorld(const RaceWorld &) = delete;
    RaceWorld &operator=(const RaceWorld &) = delete;

    struct Shot {
        hd::Painter::View view; // `shown` needs its size only
        double focus_y{};       // of the subject car, below the top
        const simulation::OriginalVehicleState &active, &stepped;
        render::NativeRaceViewport viewport;
        bool split{}; // every car is an equal part of the scene
    };
    void draw(const Shot &shot);
    void add_skid(const simulation::SkidMarkSegment &segment);
    void clear() { skids_.clear(); }
    void next_frame() { ground_.next_frame(); }
    [[nodiscard]] bool enhanced_ground() const noexcept { return ground_.enhanced(); }

  private:
    struct Skid {
        hd::Point from, to;
        std::uint64_t born{};
        int life{};
        bool ground{};
    };
    struct Item {
        std::int32_t depth{};
        std::uint8_t phase{}; // 0 before the owner's car, 2 after it
        std::function<void()> draw;
    };
    struct Effect {
        const std::optional<formats::Bm15SpriteBank> *bank{};
        std::size_t frame{};
        hd::Point at;
        hd::Layer layer{};
        bool darkens{};
    };
    using Position = std::array<double, 3>;

    [[nodiscard]] hd::Point to_map(const Position &p) const;
    [[nodiscard]] hd::Point place(const Position &p) const; // whole pixels in the hard mode
    [[nodiscard]] hd::Point car_place(const Position &p) const;
    [[nodiscard]] std::optional<std::int32_t> depth_of(const Position &p) const;
    [[nodiscard]] Position body_of(const simulation::OriginalVehicleState &state) const;

    struct LampVisual {
        std::array<hd::Point, 2> head_at{}, tail_at{}; // on the drawn car
        std::array<Position, 2> head_pos{}, head_dir{};
        std::array<float, 3> head_color{1.0F, 0.94F, 0.82F};
        float head_intensity{1.0F};
        bool braking{};
        hd::Layer layer{};
    };
    struct Car {
        CarModel model;
        std::optional<std::array<hd::Point, 4>> shadow;
        hd::Layer layer{};
        std::optional<LampVisual> lamps;
    };
    [[nodiscard]] std::optional<Car> prepare(const LoadedVehicle &vehicle,
                                             const simulation::OriginalVehicleState &state,
                                             const simulation::OriginalVehicleParameters &parameters,
                                             const Position &anchor);
    [[nodiscard]] bool hidden(const Model &model) const;
    void draw_arrow(const Model *subject);
    void setup_lighting(const hd::Painter::View &view, bool destroyed, std::size_t row);
    void log_effect_lights(std::span<const EffectLight> effects);
    [[nodiscard]] const hd::VehicleLightRig *rig_of(const LoadedVehicle &vehicle);
    [[nodiscard]] std::optional<LampVisual> lamps_of(const LoadedVehicle &vehicle,
                                                     const CarPose &pose, bool braking);
    void add_vehicle_lights(const LoadedVehicle &vehicle,
                            const simulation::OriginalVehicleState &state, const Position &anchor,
                            int priority, std::vector<hd::DynamicLightInput> &out);
    void draw_lamp_visual(const LampVisual &visual);

    void sprite(const Effect &effect);
    void shadow(const std::array<hd::Point, 4> &corners, hd::Layer layer);
    void draw_skids();
    void draw_projectile_shadows();
    void draw_explosion();
    void draw_loose_effects();
    void draw_shots();
    void draw_ghost();
    void draw_smoke_trail(std::size_t wheel);
    void draw_beam(const simulation::FunFrontProjectileWorld::Shot &shot);
    void draw_tracer(const simulation::FunFrontProjectileWorld::Shot &shot);
    void draw_dot(const Position &p, hd::Color color);
    [[nodiscard]] Model part(const render::DestructionParticle &piece,
                             const DestructionGeometry &geometry, const LoadedVehicle &vehicle);
    [[nodiscard]] const DestructionRenderMesh *projectile(int weapon) const;

    void queue_smoke();
    void queue_effects();
    void queue_debris();
    void add(std::int32_t depth, std::function<void()> draw, bool from_owner = false);
    void play(std::uint8_t phase);

    DriveScene &drive_;
    Viewer &viewer_;
    hd::ArtStore &art_;
    hd::Painter &painter_;
    hd::CourseGround ground_;
    ModelPainter models_;
    hd::Image noise_;
    std::array<hd::Image, 2> beams_{};
    std::array<std::optional<DestructionRenderMesh>, 7> projectiles_; // by weapon
    std::deque<Skid> skids_;
    std::uint32_t skid_random_{0x2545F491U};
    std::optional<hd::TrackLighting> lighting_;
    std::map<std::size_t, hd::VehicleLightRig> rigs_; // by the car's DAT resource
    hd::Image gbuf_geom_, gbuf_albedo_;
    std::array<float, 4> gbuf_rect_{};
    float gbuf_z_min_{-1.5F}, gbuf_z_max_{3.0F};
    bool has_gbuf_{};
    bool log_lights_{std::getenv("MCR_QA_LIGHT_LOG") != nullptr};
    std::string logged_lights_;

    // Only while draw() runs.
    const Shot *shot_{};
    std::optional<std::int32_t> owner_depth_;
    std::vector<Item> queue_;
    std::vector<Effect> pickups_;
    std::vector<std::size_t> loose_trails_;
    std::vector<Item> late_beams_;
    std::vector<Car> cars_;
    std::optional<std::size_t> subject_; // in cars_
};

} // namespace mcr::app::race

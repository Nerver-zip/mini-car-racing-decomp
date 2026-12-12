// MCR-13 regression for the prepared-pose projectile run mcr13-w42-quantum
// (analysis/evidence/MCR-13-TERRAIN-SLOPE-MATRIX.md, D4 and D5). The fixture
// values are float32 words of the pinned original's trace: fun_proj_state.bin
// (shot slot 0 after each tick, ticks 504-511) and fun_launch_car.bin (car
// pose and collision ellipse at tick 504). The asset part also needs the
// canonical DAT (argv[1]) and skips with status 77 when it is absent.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

// Original car pose at tick 503 (fun_proj_state.bin car record, the pose the
// native replay takes for a fire at tick 504).
// Original car at tick 504 (fun_launch_car.bin): model 0 collision ellipse
// +0x7e0 = 0.0452568382, +0x7e4 = 0.50728476, +0x7e8 = 0.0166375022 (FUN_00408110).
constexpr float original_radius = 0.0452568382F;
constexpr float original_aspect = 0.50728476F;
constexpr float original_wheel = 0.0166375022F;
constexpr float original_half_extent = 0.08921387046575546F;
constexpr double car_x = 4.2, car_y = 3.0, car_z = 0.0;
constexpr double car_yaw = 0.3999854904934082;
constexpr double car_fx = 0.921066644173936, car_fy = 0.38940497812709574;

// Shot slot 0 after the original update of ticks 504-511 (x, y, z).
constexpr std::array<std::array<float, 3U>, 8U> original_shot{{
    {4.29016733F, 3.03812051F, 0.0399999991F},
    {4.29848242F, 3.04163599F, 0.0399999991F},
    {4.30711746F, 3.04528666F, 0.0399999991F},
    {4.31607246F, 3.0490725F, 0.0399999991F},
    {4.32534695F, 3.05299354F, 0.0399999991F},
    {4.33494139F, 3.05704975F, 0.0399999991F},
    {4.34485579F, 3.06124115F, 0.0399999991F},
    {4.35508966F, 3.06556797F, 0.0355555564F},
}};
// Original Z at tick 511 (the first row that leaves the 0.04 hold).
constexpr float original_z_511 = 0.0355555564F;
constexpr float original_y_699 = 6.553635597229004F;

OriginalVehicleState car_state() {
    OriginalVehicleState car{};
    car.car_active = true;
    car.pos_x = car_x;
    car.pos_y = car_y;
    car.pos_z = car_z;
    car.yaw = car_yaw;
    car.roll = 0.0;
    car.pitch = 0.0;
    car.forward_x = car_fx;
    car.forward_y = car_fy;
    car.forward_z = 0.0;
    car.ground_z = car_z;
    return car;
}

bool owner_contact(const OriginalVehicleState& car, const OriginalVehicleParameters& params,
                   const std::array<float, 3U>& previous, const std::array<float, 3U>& current) {
    return original_projectile_vehicle_contact(
        car, params, {previous[0], previous[1], previous[2]}, {current[0], current[1], current[2]});
}

std::optional<OriginalVehicleParameters> load_model_params(const std::string& dat_path,
                                                           std::size_t model) {
    std::ifstream file(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) return std::nullopt;
    const auto parsed = mcr::formats::parse_datfile_index(raw, 475009693U);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) return std::nullopt;
    const auto resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(model, 8);
    if (!resource) return std::nullopt;
    const auto extent = index->entry(*resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size) return std::nullopt;
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(bytes);
    const auto* payload = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (!payload) return std::nullopt;
    auto params = OriginalVehicleParameters::from_model_index(model);
    if (!apply_original_model_collision_ellipse(params, *payload)) return std::nullopt;
    return params;
}

std::optional<mcr::formats::AsphaltDuellCoursePayloadView> decode_course(
    const std::string& dat_path, std::size_t resource, std::vector<std::byte>& storage) {
    std::ifstream file(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) return std::nullopt;
    const auto parsed = mcr::formats::parse_datfile_index(raw, 475009693U);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) return std::nullopt;
    const auto extent = index->entry(resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) return std::nullopt;
    storage.assign(extent->length, std::byte{});
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(storage.data()), storage.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(storage);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) return std::nullopt;
    return *course;
}

} // namespace

int main(int argc, char** argv) {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };

    // Owner contact along the original trace. The car ellipse is the model 0
    // ellipse above; the shot segments are the trace rows (previous to current).
    {
        OriginalVehicleParameters params{};
        params.bounding_radius = original_radius;
        params.aspect_scale = original_aspect;
        const auto car = car_state();
        int immunity = 6;  // FUN_00411390 spawn value for a ground-following row
        int decrements = 0;
        for (std::size_t i = 1; i < original_shot.size(); ++i) {
            const bool contact = owner_contact(car, params, original_shot[i - 1], original_shot[i]);
            // FUN_004117c0 0x411901..0x41192c: a false predicate decrements the
            // owner byte while it is above zero; a true predicate leaves it.
            if (!contact && immunity > 0) {
                --immunity;
                ++decrements;
            }
            check(!contact, "owner contact is false on ticks 505-511 of the original trace");
        }
        check(decrements == 6 && immunity == 0,
              "owner immunity 6 drops to 0 over ticks 505-510 (original trace)");
        // Discrimination guard (MCR-13 D4): the model 2 ellipse (radius
        // 0.0603818372, stretch 0.402679265) is not the original car. It keeps
        // the owner in contact through tick 510, which is the mismatch the
        // harness had before the model was selected from the snapshot.
        OriginalVehicleParameters model2 = params;
        model2.bounding_radius = 0.0603818372F;
        model2.aspect_scale = 0.402679265F;
        bool model2_contact_through_510 = true;
        for (std::size_t i = 1; i <= 6; ++i)
            model2_contact_through_510 = model2_contact_through_510 &&
                owner_contact(car, model2, original_shot[i - 1], original_shot[i]);
        check(model2_contact_through_510, "model 2 ellipse holds contact through tick 510 (guard)");
    }

    // DEVIATIONS D-32: owner immunity start on the first pass of a new shot. The
    // muzzle origin sits on the owner ellipse's front vertex, so the start depends
    // on float32 rounding of the car position (FUN_00411390 origin, FUN_0040a680
    // stores). Quantumtorpedo, prepared runs mcr13-t-w43-quantum-bank (bank,
    // yaw 0: Original immunity 6 at tick 504) and mcr13-w43-quantum (yaw 1.2:
    // immunity 5). Slot 0 positions are the Original's ticks 504-511.
    {
        OriginalVehicleParameters params{};
        params.bounding_radius = original_radius;
        params.aspect_scale = original_aspect;
        struct Pose {
            OriginalVehicleState car;
            std::array<std::array<float, 3U>, 8U> trace;
            int start;  // owner immunity after tick 504 (original)
        };
        OriginalVehicleState bank{};
        bank.car_active = true;
        bank.pos_x = 4.8;
        bank.pos_y = -3.3;
        bank.forward_x = 1.0;
        bank.forward_y = 0.0;
        bank.ground_z = 0.0;
        OriginalVehicleState w43 = bank;
        w43.pos_x = -3.37;
        w43.pos_y = 3.2;
        w43.yaw = 1.1999564714802247;
        w43.forward_x = 0.36239832441516023;
        w43.forward_y = 0.9320233121875677;
        const std::array<Pose, 2U> poses{{
            {bank, {{
                {4.89789438F, -3.29999995F, 0.0399999991F},
                {4.90692234F, -3.29999995F, 0.0399999991F},
                {4.91629744F, -3.29999995F, 0.0399999991F},
                {4.92601967F, -3.29999995F, 0.0399999991F},
                {4.93608904F, -3.29999995F, 0.0399999991F},
                {4.94650555F, -3.29999995F, 0.0399999991F},
                {4.95726967F, -3.29999995F, 0.0399999991F},
                {4.96838093F, -3.29999995F, 0.0355555564F},
            }}, 6},
            {w43, {{
                {-3.33452296F, 3.29123998F, 0.0399999991F},
                {-3.33125138F, 3.29965401F, 0.0399999991F},
                {-3.32785392F, 3.30839181F, 0.0399999991F},
                {-3.32433057F, 3.31745315F, 0.0399999991F},
                {-3.32068133F, 3.32683802F, 0.0399999991F},
                {-3.31690645F, 3.33654666F, 0.0399999991F},
                {-3.31300569F, 3.34657884F, 0.0356944427F},
                {-3.30897903F, 3.35693455F, 0.03125F},
            }}, 5},
        }};
        for (const auto& pose : poses) {
            // FUN_004117c0: the spawn point is the muzzle origin (float), then the
            // first object pass adds the acceleration (1.0 + 5/120) and advances.
            const auto muzzle = fun_weapon_muzzle(pose.car, original_half_extent);
            FunProjectileMotion motion{muzzle.origin, muzzle.direction, 1.0F};
            motion.speed += 5.0F / fun_projectile_manager_rate;
            advance_fun_projectile(motion);
            const auto& first = pose.trace[0];
            check(std::fabs(motion.position.x - first[0]) <= 1e-7F &&
                  std::fabs(motion.position.y - first[1]) <= 1e-7F &&
                  std::fabs(motion.position.z - first[2]) <= 1e-7F,
                  "first-pass position (muzzle origin plus one step) matches the original, tick 504");
            const bool first_contact = original_projectile_vehicle_contact(
                pose.car, params, muzzle.origin, motion.position);
            check(first_contact == (pose.start == 6),
                  "owner predicate on the first pass matches the original immunity start (D-32)");
            int immunity = 6 - (first_contact ? 0 : 1);
            for (std::size_t i = 1; i < pose.trace.size() && immunity > 0; ++i) {
                const bool contact = owner_contact(pose.car, params, pose.trace[i - 1], pose.trace[i]);
                if (!contact) --immunity;
            }
            check(immunity == 0, "owner immunity reaches 0 on the original schedule (D-32)");
        }
    }

    const std::filesystem::path dat_path = argc >= 2 ? std::filesystem::path(argv[1])
                                                    : std::filesystem::path{};
    std::error_code error;
    if (dat_path.empty() || !std::filesystem::exists(dat_path, error)) {
        if (failures != 0) return 1;
        std::cout << "SKIP: canonical DAT is absent (owner-contact fixture passed)\n";
        return 77;
    }

    // Model 0 is the original car's model: its ellipse equals the launch snapshot.
    const auto model0 = load_model_params(dat_path.string(), 0U);
    check(model0.has_value(), "model 0 ellipse loads from the canonical DAT");
    if (model0) {
        check(std::fabs(model0->bounding_radius - original_radius) <= 1e-7F &&
              std::fabs(model0->aspect_scale - original_aspect) <= 1e-6F &&
              std::fabs(model0->wheel_radius - original_wheel) <= 1e-7F,
              "model 0 collision ellipse equals the original car snapshot (+0x7e0/+0x7e4/+0x7e8)");
    }

    // Prepared run mcr13-w42-quantum: course resource 42, Quantumtorpedo (ID 7)
    // fired at tick 504 with the trigger held to tick 620, car held at the pose.
    std::vector<std::byte> course_bytes;
    const auto course = decode_course(dat_path.string(), 42U, course_bytes);
    check(course.has_value(), "world 42 course decodes from the canonical DAT");
    if (course && model0) {
        const auto world = CourseCollisionWorld::from_course_payload(*course);
        FunFrontProjectileWorld projectiles(world);
        projectiles.reset({7, -1, -1});
        FunRefillState equipment{};
        equipment.front[0] = {1U, 1U, 1U};
        OriginalVehicleState car = car_state();
        constexpr std::uint32_t fire_tick = 504U;
        constexpr std::uint32_t hold_until = 620U;
        std::optional<float> z_511;
        std::optional<float> y_699;
        for (std::uint32_t tick = 0; tick <= 699U; ++tick) {
            const bool held = tick >= fire_tick && tick <= hold_until;
            const bool pressed = tick == fire_tick;
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {held, false, false}, {pressed, false, false});
            if (tick == 504U) {
                check(projectiles.shots().size() == 1U && projectiles.shots()[0].owner_immunity == 6U,
                      "owner immunity is 6 at the spawn tick (original 6)");
            }
            if (tick == 510U) {
                check(projectiles.shots().size() == 1U && projectiles.shots()[0].owner_immunity == 0U,
                      "owner immunity is 0 after tick 510 (original 0)");
            }
            if (tick == 511U && projectiles.shots().size() == 1U) z_511 = projectiles.shots()[0].motion.position.z;
            if (tick == 699U && projectiles.shots().size() == 1U) y_699 = projectiles.shots()[0].motion.position.y;
        }
        check(z_511.has_value() && std::fabs(*z_511 - original_z_511) <= 1e-6F,
              "shot Z at tick 511 follows the original (D4: downward adjustment after immunity 0)");
        check(y_699.has_value() && std::fabs(*y_699 - original_y_699) <= 1e-6F,
              "shot Y at tick 699 follows the original (D5: x87 reflection and advance)");
    }

    // Prepared machine-gun boundary impact mcr13-r48-machinegun-edge-a.
    std::vector<std::byte> edge_bytes;
    const auto edge_course = decode_course(dat_path.string(), 41U, edge_bytes);
    check(edge_course.has_value(), "world 41 course decodes for machine-gun edge capture");
    if (edge_course && model0) {
        const auto world = CourseCollisionWorld::from_course_payload(*edge_course);
        FunFrontProjectileWorld projectiles(world);
        projectiles.reset({0, -1, -1});
        FunRefillState equipment{};
        equipment.front[0] = {1U, 1U, 1U};
        auto car = car_state();
        car.pos_x = -4.158753; car.pos_y = 5.352;
        car.yaw = 3.356062342934265;
        car.forward_x = -0.9770893972388816; car.forward_y = -0.2128292973332361;
        for (std::uint32_t tick = 0; tick <= 515U; ++tick) {
            const bool held = tick >= 504U && tick <= 506U;
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {held, false, false}, {tick == 504U, false, false});
            if (tick == 514U)
                check(projectiles.shots().size() == 1U, "machine-gun shot alive before original edge hit");
            if (tick != 515U) continue;
            CombatCueLog cues;
            emit_ordered_projectile_cues(&cues, projectiles.cue_requests(), tick);
            std::uint32_t rng = 0xd2f65b55U;
            resolve_projectile_cue_sounds(cues, rng);
            const auto events = cues.events();
            check(projectiles.shots().empty() && events.size() == 1U,
                  "machine-gun edge impact removes shot and emits one request");
            if (events.size() == 1U) {
                const auto sound = sound_for_cue_event(events[0]);
                check(sound && static_cast<unsigned>(*sound) == 388U && rng == 0x098520c4U &&
                          std::fabs(events[0].position[0] - (-5.055858135F)) < 2e-5F &&
                          std::fabs(events[0].position[1] - 5.156594276F) < 2e-5F,
                      "machine-gun edge cue and RNG match original capture");
            }
        }
    }

    // Prepared airborne Plasma mcr13-r52-w41-airborne-plasma-a: changing yaw at
    // launch, previous pitch, and an elevated crossing of the world-41 edge.
    if (edge_course && model0) {
        const auto world = CourseCollisionWorld::from_course_payload(*edge_course);
        FunFrontProjectileWorld projectiles(world);
        projectiles.reset({2, -1, -1});
        FunRefillState equipment{};
        equipment.front[0] = {1U, 1U, 1U};
        auto car = car_state();
        car.pos_x = -4.158753; car.pos_y = 5.352;
        car.pos_z = 0.4968749998758237; car.ground_z = 0.0;
        car.yaw = 3.3556788477372437; car.pitch = 0.019634952768683434;
        car.forward_x = -0.9770503932623845; car.forward_y = -0.2124283626114018;
        car.forward_z = 0.01570731625894836;
        projectiles.update(car, *model0, original_half_extent, equipment, {}, {});
        car.pos_z = 0.49562499982615316;
        car.yaw = 3.355391226339478; car.pitch = 0.02356194332242012;
        car.forward_x = -0.9770436397161693; car.forward_y = -0.21213261008675177;
        car.forward_z = 0.019633691144629248;
        for (std::uint32_t tick = 504U; tick <= 527U; ++tick) {
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {true, false, false}, {tick == 504U, false, false});
            if (tick != 504U && tick != 526U && tick != 527U) continue;
            check(projectiles.shots().size() == 1U, "airborne Plasma remains live across the edge");
            if (projectiles.shots().size() != 1U) continue;
            const auto& shot = projectiles.shots()[0];
            const float x = tick == 504U ? -4.281790733F :
                            tick == 526U ? -5.087853432F : -5.124492645F;
            const float y = tick == 504U ? 5.325286388F :
                            tick == 526U ? 5.150274754F : 5.142319679F;
            check(std::fabs(shot.motion.position.x - x) < 2e-5F &&
                      std::fabs(shot.motion.position.y - y) < 2e-5F &&
                      std::fabs(shot.motion.direction.x - (-0.977043629F)) < 2e-5F &&
                      std::fabs(shot.motion.direction.y - (-0.212132648F)) < 2e-5F &&
                      std::fabs(shot.motion.direction.z - 0.019633692F) < 2e-5F,
                  "airborne Plasma launch and boundary crossing match original");
        }

        // Same prepared airborne pose, machine gun instead of Plasma (round 53).
        // The grounded reference expires at the edge; this shot clears it and
        // later expires against the rising ground.
        FunFrontProjectileWorld machinegun(world);
        machinegun.reset({0, -1, -1});
        equipment.front[0] = {1U, 1U, 1U};
        car.pos_z = 0.4968749998758237;
        car.yaw = 3.3556788477372437; car.pitch = 0.019634952768683434;
        car.forward_x = -0.9770503932623845; car.forward_y = -0.2124283626114018;
        car.forward_z = 0.01570731625894836;
        for (std::uint32_t tick = 0; tick < 504U; ++tick)
            machinegun.update(car, *model0, original_half_extent, equipment, {}, {});
        car.pos_z = 0.49562499982615316;
        car.yaw = 3.355391226339478; car.pitch = 0.02356194332242012;
        car.forward_x = -0.9770436397161693; car.forward_y = -0.21213261008675177;
        car.forward_z = 0.019633691144629248;
        for (std::uint32_t tick = 504U; tick <= 560U; ++tick) {
            machinegun.update(car, *model0, original_half_extent, equipment,
                              {true, false, false}, {tick == 504U, false, false});
            if (tick == 515U) {
                check(machinegun.shots().size() == 1U, "airborne machine gun crosses the original edge");
                if (machinegun.shots().size() == 1U) {
                    const auto& shot = machinegun.shots()[0];
                    check(std::fabs(shot.motion.position.x - (-5.124492645F)) < 2e-5F &&
                              std::fabs(shot.motion.position.y - 5.142319679F) < 2e-5F &&
                              std::fabs(shot.motion.position.z - 0.555039287F) < 2e-5F,
                          "airborne machine-gun boundary crossing matches original");
                }
            }
            if (tick == 560U)
                check(machinegun.shots().empty() && machinegun.expired().size() == 1U &&
                          machinegun.expired()[0].reason == FunProjectileExpiry::ground,
                      "airborne machine gun expires on ground at the original tick");
        }
    }

    // Prepared world-43 Missile ascent mcr13-r189-w43-missile-ascent.
    // Samples are Original post-update projectile state, not a native fit.
    std::vector<std::byte> steep_bytes;
    const auto steep = decode_course(dat_path.string(), 43U, steep_bytes);
    check(steep.has_value(), "world 43 course decodes from the canonical DAT");
    if (steep && model0) {
        const auto world = CourseCollisionWorld::from_course_payload(*steep);
        FunFrontProjectileWorld projectiles(world);
        projectiles.reset({3, -1, -1});
        FunRefillState equipment{};
        equipment.front[0] = {1U, 1U, 1U};
        auto car = car_state();
        car.pos_x = -3.37;
        car.pos_y = 3.2;
        car.yaw = 1.5707004532007447;
        car.forward_x = 9.587359400504985e-05;
        car.forward_y = 0.999999995404127;
        struct Sample { std::uint32_t tick; float x, y, z, ground; };
        constexpr std::array<Sample, 5U> samples{{
            {504U, -3.369990349F, 3.298241615F, 0.039999999F, 0.0F},
            {544U, -3.369901180F, 4.228796959F, 0.037514124F, 0.007514125F},
            {564U, -3.369816780F, 5.110741615F, 0.276905328F, 0.246905327F},
            {584U, -3.369705915F, 6.266297817F, 0.662637889F, 0.632637918F},
            {604U, -3.369586706F, 7.516297817F, 0.779999971F, 0.75F},
        }};
        std::size_t next = 0U;
        for (std::uint32_t tick = 0; tick <= 634U; ++tick) {
            const bool held = tick >= 504U && tick <= 620U;
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {held, false, false}, {tick == 504U, false, false});
            if (next < samples.size() && tick == samples[next].tick) {
                const auto& expected = samples[next++];
                check(projectiles.shots().size() == 1U, "steep Missile remains live at sample");
                if (projectiles.shots().size() == 1U) {
                    const auto& shot = projectiles.shots()[0];
                    check(std::fabs(shot.motion.position.x - expected.x) < 2e-5F &&
                              std::fabs(shot.motion.position.y - expected.y) < 2e-5F &&
                              std::fabs(shot.motion.position.z - expected.z) < 2e-5F &&
                              std::fabs(shot.ground_height - expected.ground) < 2e-5F,
                          "steep Missile ascent matches Original samples");
                }
            }
            if (tick == 634U)
                check(projectiles.shots().empty() && projectiles.expired().size() == 1U &&
                          projectiles.expired()[0].reason == FunProjectileExpiry::edge,
                      "steep Missile reaches the Original edge-expiry tick");
        }
    }

    // Prepared world-47 crest run mcr13-r45-w47-quantum-crest-a. The original
    // projectile climbs to the plateau, reflects, and descends again.
    std::vector<std::byte> crest_bytes;
    const auto crest = decode_course(dat_path.string(), 47U, crest_bytes);
    check(crest.has_value(), "world 47 course decodes from the canonical DAT");
    if (crest && model0) {
        const auto world = CourseCollisionWorld::from_course_payload(*crest);
        FunFrontProjectileWorld projectiles(world);
        projectiles.reset({7, -1, -1});
        FunRefillState equipment{};
        equipment.front[0] = {1U, 1U, 1U};
        auto car = car_state();
        car.pos_x = 0.0;
        car.pos_y = 2.4;
        car.yaw = 0.0;
        car.forward_x = 1.0;
        car.forward_y = 0.0;
        struct Sample { std::uint32_t tick; float x, y, z, dx, dy, ground; };
        constexpr std::array<Sample, 5U> samples{{
            {617U, 3.315255642F, 2.400000095F, 0.029999999F, 1.0F, 0.0F, 0.0F},
            {647U, 4.914211750F, 2.400000095F, 0.270779788F, 1.0F, 0.0F, 0.240779802F},
            {700U, 8.005881310F, 2.400000095F, 0.529999971F, 1.0F, 0.0F, 0.5F},
            {710U, 8.506680489F, 2.453076124F, 0.529999971F, -0.414887071F, 0.909872949F, 0.5F},
            {1000U, 0.910240173F, 5.225152969F, 0.222688988F, -0.892640591F, -0.450769097F, 0.192688987F},
        }};
        std::size_t next = 0U;
        for (std::uint32_t tick = 0; tick <= samples.back().tick; ++tick) {
            const bool held = tick >= 504U && tick <= 620U;
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {held, false, false}, {tick == 504U, false, false});
            if (tick != samples[next].tick) continue;
            const auto& expected = samples[next++];
            check(projectiles.shots().size() == 1U, "crest Quantumtorpedo remains live at sample");
            if (projectiles.shots().size() != 1U) continue;
            const auto& shot = projectiles.shots()[0];
            check(std::fabs(shot.motion.position.x - expected.x) < 2e-5F &&
                      std::fabs(shot.motion.position.y - expected.y) < 2e-5F &&
                      std::fabs(shot.motion.position.z - expected.z) < 2e-5F &&
                      std::fabs(shot.motion.direction.x - expected.dx) < 2e-5F &&
                      std::fabs(shot.motion.direction.y - expected.dy) < 2e-5F &&
                      std::fabs(shot.ground_height - expected.ground) < 2e-5F,
                  "crest Quantumtorpedo sample matches original trajectory");
        }

        // Same two-car setup and pose, with Plasma prepared instead of Quantumtorpedo
        // (mcr13-r51-w47-plasma-crest-a). Its unchanged Z falls below rising ground.
        projectiles.reset({2, -1, -1});
        equipment.front[0] = {1U, 1U, 1U};
        car = car_state();
        car.pos_x = 0.0;
        car.pos_y = 2.4;
        car.yaw = 0.0;
        car.forward_x = 1.0;
        car.forward_y = 0.0;
        for (std::uint32_t tick = 0; tick <= 601U; ++tick) {
            const bool held = tick >= 504U && tick <= 620U;
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {held, false, false}, {tick == 504U, false, false});
            if (tick == 590U || tick == 600U) {
                check(projectiles.shots().size() == 1U, "crest Plasma remains live before ground contact");
                if (projectiles.shots().size() == 1U) {
                    const auto& shot = projectiles.shots()[0];
                    const float x = tick == 590U ? 3.351711273F : 3.726710320F;
                    const float ground = tick == 590U ? 0.000280397F : 0.039677009F;
                    check(std::fabs(shot.motion.position.x - x) < 2e-5F &&
                              std::fabs(shot.motion.position.z - 0.04F) < 2e-5F &&
                              std::fabs(shot.ground_height - ground) < 2e-5F,
                          "crest Plasma height and ground match the original");
                }
            }
            if (tick == 601U)
                check(projectiles.shots().empty() && projectiles.expired().size() == 1U &&
                          projectiles.expired()[0].reason == FunProjectileExpiry::ground,
                      "crest Plasma expires on rising ground at the original tick");
        }

        // r63: original model-0 Plasma fired from a prepared banked pose near
        // the world-47 edge. It reflects before returning to the owner.
        projectiles.reset({2, -1, -1});
        equipment.front[0] = {1U, 1U, 1U};
        car = car_state();
        car.pos_x = 5.0; car.pos_y = 3.2; car.pos_z = 0.25530800223350525;
        car.ground_z = 0.25530800223350525;
        car.yaw = 1.5707004532007447; car.pitch = 0.000016221340047195554;
        car.roll = -0.16775786876678467;
        car.forward_x = 0.00009587359399243617; car.forward_y = 0.999999995272561;
        car.forward_z = 0.00001622134004648416;
        for (std::uint32_t tick = 0; tick <= 510U; ++tick) {
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {tick >= 504U, false, false}, {tick == 504U, false, false});
            if (tick == 506U || tick == 507U) {
                check(projectiles.shots().size() == 1U, "banked Plasma alive at edge");
                if (projectiles.shots().size() == 1U) {
                    const auto& shot = projectiles.shots()[0];
                    const float y = tick == 506U ? 3.401713610F : 3.364213705F;
                    const float dy = tick == 506U ? 1.0F : -1.0F;
                    check(std::fabs(shot.motion.position.x - 4.99334F) < 2e-5F &&
                              std::fabs(shot.motion.position.y - y) < 2e-5F &&
                              std::fabs(shot.motion.position.z - 0.29475F) < 2e-5F &&
                              std::fabs(shot.motion.direction.y - dy) < 2e-5F &&
                              std::fabs(shot.ground_height - 0.25418F) < 2e-5F,
                          "banked Plasma edge reflection matches original samples");
                }
            }
            if (tick == 510U)
                check(projectiles.shots().empty() && car.current_health == 50,
                      "reflected Plasma returns to its owner at original tick");
        }

        // r64 repeats the prepared pose with Quantumtorpedo: it follows the
        // bank and reflects at the same edge before returning to its owner.
        projectiles.reset({7, -1, -1});
        equipment.front[0] = {1U, 1U, 1U};
        car.current_health = 80;
        car.vel_x = car.vel_y = 0.0;
        for (std::uint32_t tick = 0; tick <= 523U; ++tick) {
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {tick >= 504U, false, false}, {tick == 504U, false, false});
            if (tick == 514U || tick == 515U) {
                check(projectiles.shots().size() == 1U, "banked Quantumtorpedo alive at edge");
                if (projectiles.shots().size() == 1U) {
                    const auto& shot = projectiles.shots()[0];
                    const float y = tick == 514U ? 3.403797150F : 3.391297102F;
                    const float dy = tick == 514U ? 1.0F : -1.0F;
                    check(std::fabs(shot.motion.position.y - y) < 2e-5F &&
                              std::fabs(shot.motion.position.z - 0.28418F) < 2e-5F &&
                              std::fabs(shot.motion.direction.y - dy) < 2e-5F &&
                              std::fabs(shot.ground_height - 0.25418F) < 2e-5F,
                          "banked Quantumtorpedo edge reflection matches original samples");
                }
            }
            if (tick == 523U)
                check(projectiles.shots().empty() && car.current_health == -20,
                      "reflected Quantumtorpedo returns to its owner at original tick");
        }
        // r204: oblique Plasma on the world-47 bank. The original car slides;
        // retaining its recorded firing pose here tests the projectile after launch.
        projectiles.reset({2, -1, -1});
        equipment.front[0] = {1U, 1U, 1U};
        car = car_state();
        car.pos_x = 4.999898715901362; car.pos_y = 3.1998422719468915;
        car.pos_z = car.ground_z = 0.2552908658981323;
        car.yaw = 0.9999637262335206; car.pitch = 0.0908764973282814;
        car.roll = -0.14097008109092712;
        car.forward_x = 0.5381031843986549; car.forward_y = 0.8379791970188377;
        car.forward_z = 0.09075146447133088;
        for (std::uint32_t tick = 0; tick <= 571U; ++tick) {
            projectiles.update(car, *model0, original_half_extent, equipment,
                               {tick >= 504U, false, false}, {tick == 504U, false, false});
            if (tick == 507U || tick == 508U || tick == 570U || tick == 571U) {
                check(projectiles.shots().size() == 1U, "oblique banked Plasma remains live");
                if (projectiles.shots().size() == 1U) {
                    const auto& shot = projectiles.shots()[0];
                    const bool first = tick < 550U;
                    const bool reflected = tick == 508U || tick == 571U;
                    const float expected_y = tick == 507U ? 3.4003112316F :
                        tick == 508U ? 3.3688869476F : tick == 570U ? 1.4205836058F : 1.4520077705F;
                    const float expected_ground = tick == 507U ? 0.2759600282F :
                        tick == 508U ? 0.2793772817F : tick == 570U ? 0.4880119860F : 0.4901477993F;
                    const float expected_dy = (first != reflected ? 1.0F : -1.0F) * 0.8379791975F;
                    check(std::fabs(shot.motion.position.y - expected_y) < 2e-5F &&
                              std::fabs(shot.motion.direction.x - 0.5381032228F) < 2e-5F &&
                              std::fabs(shot.motion.direction.y - expected_dy) < 2e-5F &&
                              std::fabs(shot.ground_height - expected_ground) < 2e-5F,
                          "oblique Plasma reflections and bank height match original samples");
                }
            }
        }
    }

    if (failures != 0) {
        std::cerr << failures << " original-trace projectile check(s) failed\n";
        return 1;
    }
    std::cout << "original-trace projectile checks passed\n";
    return 0;
}

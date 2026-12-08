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

    if (failures != 0) {
        std::cerr << failures << " original-trace projectile check(s) failed\n";
        return 1;
    }
    std::cout << "original-trace projectile checks passed\n";
    return 0;
}

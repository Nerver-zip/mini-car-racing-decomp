// Independent Fun grid replay. Input is a course, roster and key masks only.
// No reference state or prepared-pose option is accepted by this producer.
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace mcr;
using namespace mcr::simulation;

std::vector<std::byte> load(std::ifstream& dat, const formats::DatfileIndex& index,
                            std::size_t id, std::size_t limit) {
    const auto entry = index.entry(id);
    if (!entry || entry->length > limit) throw std::runtime_error("invalid resource extent");
    std::vector<std::byte> bytes(entry->length);
    dat.seekg(entry->offset);
    dat.read(reinterpret_cast<char*>(bytes.data()), entry->length);
    return bytes;
}

CombatScriptInput request(unsigned mask) {
    if (mask & ~0xdfU) throw std::runtime_error("unsupported command");
    CombatScriptInput result{};
    result.vehicle = original_input_from_drive_keys(mask & 4U, mask & 8U, mask & 1U, mask & 2U);
    result.raw_front_input = true;
    result.fire_held[0] = (mask & 64U) != 0;
    result.rear_held = (mask & 128U) != 0;
    result.extra_held = (mask & 16U) != 0;
    return result;
}

void emit(int tick, const CombatParticipantSpec& spec, const OriginalVehicleState& s, const FunRefillState& inventory, int score,
          bool low_health = false, std::uint32_t buttons = 0) {
    std::cout << tick << ',' << +spec.id;
    const auto out = [](auto v) { std::cout << ',' << +v; };
    out(s.pos_x); out(s.pos_y); out(s.pos_z); out(s.vel_x); out(s.vel_y); out(s.vel_z);
    out(s.speed_negative ? -s.speed : s.speed); out(s.yaw); out(s.forward_x); out(s.forward_y);
    out(s.pitch); out(s.roll); out(s.ctrl_steer_target); out(s.ctrl_throttle_target);
    out(s.ctrl_steer); out(s.ctrl_throttle);
    out(s.grip_state); out(static_cast<int>(s.contact_state)); out(s.current_layer);
    out(s.published_face_id()); out(s.surface_index); out(s.car_active);
    out(s.current_health); out(s.max_health); out(s.fun_last_damage_source);
    out(s.fun_recent_damage_ticks); out(score); out(s.respawn_timer); out(s.glue_active);
    out(s.recovery_timer); out(s.booster_timer); out(s.emp.mask);
    for (auto value : s.emp.remaining) out(value);
    for (const auto& slot : inventory.front) out(slot.remaining);
    out(inventory.rear_remaining); out(inventory.extra_remaining); out(inventory.special_remaining);
    out(low_health); out(buttons); out(s.finish_lock); out(s.fun_ram_booster_source);
    out(inventory.special_capacity); out(spec.rear_weapon_id); out(inventory.rear_factor);
    out(spec.extra_id); out(inventory.extra_capacity);
    for (std::size_t i = 0; i < inventory.front.size(); ++i) {
        out(spec.front_weapon_ids[i]); out(inventory.front[i].factor);
    }
    out(s.ground_z); out(s.forward_z); out(s.booster_accel);
    out(s.slope_magnitude); out(s.slope_azimuth);
    std::cout << '\n';
}
// Consumer tags are independent of the original call addresses. The Python
// projection maps them to the recorded calls for initial or replacement placement.
struct DrawTrace {
    unsigned draws{};
    unsigned cosmetic_draws{};
    int tick{-2};
    static void record(void* opaque, PickupDraw kind, std::uint32_t before, std::uint32_t result,
                       std::uint32_t after) noexcept {
        auto& trace = *static_cast<DrawTrace*>(opaque);
        std::cout << "R," << trace.tick << ',' << trace.draws++ << ',' << static_cast<int>(kind)
                  << ',' << before << ',' << result << ',' << after << '\n';
    }
    static void cosmetic(void* opaque, FunCosmeticDraw kind, std::uint32_t before, std::uint32_t result,
                         std::uint32_t after) noexcept {
        auto& trace = *static_cast<DrawTrace*>(opaque);
        std::cout << "C," << trace.tick << ',' << trace.cosmetic_draws++ << ',' << static_cast<int>(kind)
                  << ',' << before << ',' << result << ',' << after << '\n';
    }
};

// The headless consumer needs neither a viewport nor pixels. A clipped line
// emits one lifetime draw per accepted raster record, not one per wheel.
// Preserve each wheel's last stepped coordinate and phase across ticks.
struct SkidDraws {
    const render::NativeVisibilityMap& map;
    std::array<float, 2> offsets;
    FunCosmeticRng& rng;
    FunCosmeticObserver observer;
    struct Driver {
        bool active{};
        std::array<render::NativeSkidRasterPoint, 4> points{};
        std::array<std::uint8_t, 4> phases{};
    };
    std::array<Driver, 8> states{};
    render::NativeSkidRasterPool pool{};

    int tick{};
    static void step(void* data, FunVehiclePhase phase, std::uint8_t i, const OriginalVehicleState& state) {
        auto& self = *static_cast<SkidDraws*>(data);
        if (phase == FunVehiclePhase::contact) return;
        if (phase == FunVehiclePhase::finalize) {
            self.update(i, state);
            return;
        }
        std::cout << "P," << self.tick << ',' << static_cast<int>(phase) << ',' << +i << ','
                  << state.pos_x << ',' << state.pos_y << ',' << state.pos_z << ','
                  << state.vel_x << ',' << state.vel_y << ',' << state.vel_z << ',' << state.yaw
                  << ',' << state.current_health << ',' << state.fun_last_damage_source
                  << ',' << state.fun_recent_damage_ticks << '\n';
    }
    void update(std::uint8_t i, const OriginalVehicleState& state) {
        auto& driver = states.at(i);
        if (!state.skidmark_active || !state.car_active) {
            driver.active = false;
            return;
        }
        for (std::size_t w = 0; w < driver.points.size(); ++w) {
            const auto xy = render::project_original_race_world_point(
                state.wheel_positions[w], render::original_race_camera_matrix(), offsets).value();
            const render::NativeSkidRasterPoint end{xy[0], xy[1]};
            if (!driver.active) {
                driver.points[w] = end;
                continue;
            }
            const auto start = driver.points[w];
            const render::NativeVisibilityBounds bounds{
                std::min(start.x, end.x), std::min(start.y, end.y),
                std::max(start.x, end.x)+1, std::max(start.y, end.y)+1};
            const auto visibility = std::get<render::NativeVisibilityRuns>(
                render::build_native_visibility_runs(map.grid(), bounds, 0, 0));
            const auto line = std::get<render::NativeSkidRasterLine>(render::rasterize_native_skid_line(
                start, end, driver.phases[w], visibility, bounds.top,
                render::native_skid_visibility_mode(state.surface_material)));
            driver.points[w] = line.endpoint;
            driver.phases[w] = line.pattern_state;
            for (const auto& record : line.records) {
                if (!record.mask) continue;
                auto before = rng.state_value();
                if (pool.records().size() == render::kOriginalSkidRasterRecordCapacity) {
                    // Decode the intervening eviction draw without advancing the
                    // live stream twice. add_record owns both draws.
                    observer.draw(FunCosmeticDraw::skid_replacement, before);
                }
                pool.add_record(record, rng.state());
                observer.observe(FunCosmeticDraw::skid_lifetime, before, rng.state_value());
            }
        }
        driver.active = true;
    }
};

void emit_objects(int t, CombatScenario& simulation, int drivers, const FunGameplayRng& rng,
                  const DrawTrace& events, const FunCosmeticRng& cosmetic) {
    const auto& pool = simulation.object_clock().pool;
    std::array<int, FunRearObjectPool::capacity> owners;
    owners.fill(255);
    for (int i = 0; i < drivers; ++i)
        for (const auto& mine : simulation.rear_objects(i)) owners.at(mine.slot) = mine.deployer;
    std::cout << "G," << t << ',' << rng.state_value() << ',' << events.draws
              << ',' << cosmetic.state_value() << ',' << pool.active_count() << '\n';
    for (std::size_t i = 0; i < owners.size(); ++i) {
        const auto& o = pool.at(i);
        if (o.timer < 0) continue;
        // The native pickup store retains the sampled point. The collision
        // point for Ammo Up has the definition offset added at 0x40f88f.
        const float z = o.z + (o.kind == 10 ? 0.01F : 0.0F);
        std::cout << "O," << t << ',' << i << ',' << o.x << ',' << o.y << ',' << z
                  << ',' << o.kind << ',' << o.timer << ',' << owners[i] << '\n';
    }
}
} // namespace

static std::int32_t match(const char* path, bool keep, DrawTrace& events,
                  FunGameplayRng& gameplay, FunCosmeticRng& cosmetic, std::int32_t prior_face = 0) {
    int world_id, drivers, end;
    std::uint32_t seed;
    if (!(std::cin >> world_id >> drivers >> end >> seed) || world_id < 41 || world_id > 51 ||
        (keep ? drivers != 1 : drivers < 2 || drivers > 8) || end < 0 || end > 4000) throw std::runtime_error("invalid plan");
    std::ifstream dat(path, std::ios::binary | std::ios::ate);
    dat.exceptions(std::ios::failbit | std::ios::badbit);
    const auto size = static_cast<std::uint64_t>(dat.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    dat.seekg(0);
    dat.read(reinterpret_cast<char*>(header.data()), header.size());
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(header, size));
    const auto track = load(dat, index, world_id, formats::asphalt_duell_course_max_payload_size);
    const auto course = std::get<formats::AsphaltDuellCoursePayloadView>(
        formats::decode_asphalt_duell_course_payload(track));
    auto world = CourseCollisionWorld::from_course_payload(course);
    CombatScenarioConfig config;
    if (keep) config.session = {FunMode::keep_flag, FunLimitKind::score, 1, 1};
    config.vehicle_collisions = true;
    config.keep_telemetry = false;
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    std::vector<OriginalVehicleParameters> parameters;
    for (int i = 0; i < drivers; ++i) {
        int model, front, rear, special;
        if (!(std::cin >> model >> front >> rear >> special) || model < 0 || model > 7 ||
            front < -1 || front > 8 || rear < -1 || rear > 4 || special < 0 || special > 4)
            throw std::runtime_error("invalid roster");
        const auto resource = formats::asphalt_duell_vehicle_model_resource_id(model, 8).value();
        const auto vehicle = load(dat, index, resource, formats::asphalt_duell_mesh_max_payload_size);
        const auto mesh = std::get<formats::AsphaltDuellMeshPayloadView>(
            formats::decode_asphalt_duell_mesh_payload(vehicle));
        auto spec = production_participant(static_cast<std::uint8_t>(i), model, mesh);
        spec.engine_upgrade_level = spec.tire_upgrade_level = spec.armor_upgrade_level = 0;
        auto params = OriginalVehicleParameters::from_model_index(model, 0, 0, 0);
        if (!apply_original_model_collision_ellipse(params, mesh)) throw std::runtime_error("bad model");
        const auto body = original_vehicle_collision_inputs(mesh, params).value();
        spec.collision_extents = body.extents;
        spec.collision_mass = body.mass;
        spec.initial = make_original_vehicle_start_state(course.start_slot(i).value(), mesh);
        spec.initial.max_health = spec.initial.current_health = params.max_health;
        spec.initial.fun_self_index = i;
        spec.initial.speed = params.setup_speed;
        // The pre-query grid still publishes the preceding match's face.
        spec.initial.face_id = prior_face;
        spec.muzzle_half_extent = original_model_start_half_extent(mesh);
        if (front >= 0) {
            spec.front_weapon_ids[0] = front;
            spec.equipment.front[0] = {1U, front == 0 ? 10U : 1U, 0U};
        }
        if (rear >= 0) {
            spec.rear_weapon_id = rear;
            spec.equipment.rear_factor = spec.equipment.rear_multiplier = 1;
        }
        if (special == 1) spec.ram_booster = spec.initial.fun_ram_booster_source = true;
        if (special == 2) spec.equipment.special_capacity = 1U;
        if (special >= 3) {
            spec.extra_id = special - 3;
            spec.equipment.extra_capacity = 1U;
        }
        refill_fun_equipment(spec.equipment);
        emit(-2, spec, spec.initial, spec.equipment, 0);
        config.participants.push_back(spec);
        parameters.push_back(params);
    }
    // The initialization step precedes the first visible input poll at tick zero.
    for (auto& spec : config.participants) {
        if (!step_original_vehicle(spec.initial, {}, parameters[spec.id], world, nullptr, nullptr,
                                   true, &spec.equipment.special_remaining))
            throw std::runtime_error("grid initialization rejected");
        spec.initial.tick = 0;
        emit(-1, spec, spec.initial, spec.equipment, 0);
    }
    for (int t = 0; t <= end; ++t) {
        for (auto& spec : config.participants) {
            unsigned mask;
            if (!(std::cin >> mask)) throw std::runtime_error("short command stream");
            spec.script.push_back(request(mask));
        }
    }
    events.tick = -2;
    gameplay.seed_once(seed);
    CombatScenario simulation(world, std::move(config));
    simulation.record_projectile_motion(true);
    const FunCosmeticObserver observer{DrawTrace::cosmetic, &events};
    simulation.initialize_objects(world, gameplay, cosmetic, {DrawTrace::record, &events}, observer);
    const auto visibility = render::decode_native_visibility_map(track).value();
    SkidDraws skids{visibility, {std::bit_cast<float>(course.metadata_words[0]),
                                 std::bit_cast<float>(course.metadata_words[1])}, cosmetic, observer};
    std::cout << "I," << gameplay.state_value() << ',' << events.draws << ',' << cosmetic.state_value() << '\n';
    for (int t = 0; t <= end; ++t) {
        skids.tick = events.tick = t;
        const auto& row = simulation.step(SkidDraws::step, &skids);
        unsigned sequence{};
        for (const auto& event : row.events) {
            const auto emit_event = [&](int phase, int kind, int actor, int value) {
                std::cout << "E," << t << ',' << phase << ',' << sequence++ << ',' << kind
                          << ',' << actor << ',' << +event.participant << ',' << value
                          << ',' << event.blocked << '\n';
            };
            switch (event.kind) {
            case CombatEventKind::respawned:
                emit_event(0, 3, event.participant, simulation.car(event.participant).current_health);
                break;
            case CombatEventKind::vehicle_collision:
                emit_event(1, 1, event.source.value(), event.count);
                break;
            case CombatEventKind::rear_charge:
                emit_event(2, 2, event.participant, event.count);
                break;
            case CombatEventKind::cluster_expired:
                emit_event(3, 6, event.participant, event.count);
                break;
            case CombatEventKind::pickup:
                std::cout << "E," << t << ",3," << sequence++ << ",5," << +event.participant
                          << ',' << event.count << ',' << event.weapon_id << ",0\n";
                break;
            case CombatEventKind::destroyed:
                emit_event(4, 4, event.source.value_or(255U), event.credited);
                break;
            default: throw std::runtime_error("unsupported rear event in independent grid");
            }
        }
        skids.pool.step_lifetimes();
        emit_objects(t, simulation, drivers, gameplay, events, cosmetic);
        if (keep) {
            const auto& session = simulation.session();
            std::cout << "K," << t << ',' << (session.carrier() ? static_cast<int>(*session.carrier()) : -1)
                      << ',' << session.keep_counter() << ',' << session.score(0)
                      << ',' << session.finish_runout_remaining() << ',' << simulation.car(0).finish_lock << '\n';
        }
        std::size_t index = 0;
        for (const auto& update : simulation.projectile_motion()) {
            const auto& shot = update.shot;
            const auto& pos = shot.motion.position;
            const auto& dir = shot.motion.direction;
            std::cout << "M," << t << ',' << index++ << ',' << update.target
                      << ',' << pos.x << ',' << pos.y << ',' << pos.z
                      << ',' << dir.x << ',' << dir.y << ',' << dir.z << ',' << shot.motion.speed
                      << ',' << shot.ground_height << ',' << shot.weapon_id << ',' << +shot.owner
                      << ',' << +shot.owner_immunity << ',' << +shot.layer
                      << ',' << +shot.hit_participant_mask << ',' << shot.lifetime << '\n';
        }
        for (const auto& test : simulation.projectile_predicates())
            std::cout << "V," << t << ',' << test.slot << ',' << +test.participant << ',' << test.contact
                      << ',' << +test.owner << ',' << test.weapon << ',' << +test.immunity << ',' << +test.mask << '\n';
        for (const auto& hit : row.hits)
            std::cout << "H," << t << ',' << +hit.attacker << ',' << +hit.victim << ',' << hit.weapon_id << '\n';
        const auto shots = simulation.global_shots();
        std::cout << "T," << t << ',' << shots.size() << '\n';
        for (std::size_t slot = 0; slot < shots.size(); ++slot) {
            const auto& shot = shots[slot];
            const auto& pos = shot.motion.position;
            const auto& dir = shot.motion.direction;
            std::cout << "S," << t << ',' << slot << ',' << pos.x << ',' << pos.y << ',' << pos.z
                      << ',' << dir.x << ',' << dir.y << ',' << dir.z << ',' << shot.motion.speed
                      << ',' << shot.ground_height << ',' << shot.weapon_id << ',' << +shot.owner
                      << ',' << +shot.owner_immunity << ',' << +shot.layer << ',' << +shot.hit_participant_mask << ',' << shot.lifetime
                      << '\n';
        }
        for (const auto& p : row.participants)
            emit(t, simulation.participant_spec(p.id), simulation.car(p.id), simulation.equipment(p.id), simulation.session().score(p.id),
                 simulation.low_health_latched(p.id), simulation.sampled_buttons(p.id));
    }
    return simulation.car(0).published_face_id();
}

int main(int argc, char** argv) try {
    const bool keep = argc == 3 && std::string_view(argv[2]) == "--keep";
    if (!keep && argc != 2) throw std::runtime_error("expected DAT [--keep]");
    DrawTrace events;
    FunGameplayRng gameplay;
    FunCosmeticRng cosmetic;
    const auto prior_face = match(argv[1], keep, events, gameplay, cosmetic);
    if (keep) {
        std::cout << "NEXT\n";
        match(argv[1], true, events, gameplay, cosmetic, prior_face);
    }
    if (!(std::cin >> std::ws).eof()) throw std::runtime_error("trailing controls");
    return std::cout ? 0 : 2;
} catch (const std::exception& error) {
    std::cerr << "Fun grid: " << error.what() << '\n';
    return 2;
}

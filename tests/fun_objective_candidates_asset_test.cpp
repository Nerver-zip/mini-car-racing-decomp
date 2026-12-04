#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"
#include "mcr/simulation/fun_initial_pickups.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <variant>
#include <vector>

namespace {

std::uint64_t objective_candidate_record_fnv1a64(
    const std::vector<mcr::simulation::FunObjectiveCandidate>& candidates) {
    std::uint64_t hash = 14695981039346656037ULL;
    const auto append = [&hash](std::uint8_t value) {
        hash ^= value;
        hash *= 1099511628211ULL;
    };
    for (const auto& candidate : candidates) {
        append(static_cast<std::uint8_t>(candidate.face_index & 0xffU));
        append(static_cast<std::uint8_t>((candidate.face_index >> 8U) & 0xffU));
        append(candidate.grid_x);
        append(candidate.grid_y);
    }
    return hash;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != 475009693U || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }
    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, 475009693U);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }
    for (std::size_t resource = 41; resource <= 51; ++resource) {
        const auto extent = index->entry(resource);
        if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
            std::cerr << "FAIL: course extent " << resource << '\n';
            return 1;
        }
        std::vector<std::byte> bytes(extent->length);
        file.clear();
        file.seekg(extent->offset);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
            std::cerr << "FAIL: course read " << resource << '\n';
            return 1;
        }
        const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(bytes);
        const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (!course || !course->has_face_grid) {
            std::cerr << "FAIL: course decode or face grid " << resource << '\n';
            return 1;
        }
        bool has_capture_line = false;
        for (std::size_t i = 0; i < course->checkpoint_segment_count; ++i) {
            const auto segment = course->checkpoint_segment(i);
            if (segment && segment->kind == 2U &&
                std::isfinite(segment->p0.x) && std::isfinite(segment->p0.y) &&
                std::isfinite(segment->p1.x) && std::isfinite(segment->p1.y) &&
                (segment->p0.x != segment->p1.x || segment->p0.y != segment->p1.y)) {
                has_capture_line = true;
                break;
            }
        }
        if (!has_capture_line) {
            std::cerr << "FAIL: no valid capture line on course " << resource << std::endl;
            return 1;
        }
        const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(*course);
        std::vector<std::uint32_t> expected_cell, actual_cell;
        const float grid_extent = course->world_half_extent();
        const float grid_cell_size = course->face_grid_cell_size();
        const auto grid_dim = course->face_grid_dimension();
        for (std::uint32_t gy = 0; gy < grid_dim; ++gy) {
            for (std::uint32_t gx = 0; gx < grid_dim; ++gx) {
                expected_cell.clear();
                const auto range = course->face_grid_cell(
                    static_cast<std::size_t>(gy) * grid_dim + gx);
                if (range && range->count > 0 && range->count <= 400) {
                    for (std::int16_t i = 0; i < range->count; ++i) {
                        if (const auto face = course->face_grid_ref_index(
                                static_cast<std::size_t>(range->first_ref) +
                                static_cast<std::size_t>(i))) {
                            expected_cell.push_back(*face);
                        }
                    }
                }
                const float px = -grid_extent +
                    (static_cast<float>(gx) + 0.5F) * grid_cell_size;
                const float py = -grid_extent +
                    (static_cast<float>(gy) + 0.5F) * grid_cell_size;
                world.collect_face_grid_cell(px, py, actual_cell);
                if (actual_cell != expected_cell) {
                    std::cerr << "FAIL: source face-grid references " << resource
                              << " cell " << gx << ',' << gy << std::endl;
                    return 1;
                }
            }
        }
        const auto candidates = mcr::simulation::build_fun_objective_candidates(world);
        // Isolated original CTF run 20261203T130811Z-1411420: the
        // first observed RNG word scales to index 349 for 509 candidates.
        if (resource == 41) {
            // Full ordered records from isolated original CTF run
            // 20261204T045140Z-2768890, pinned executable SHA-256
            // 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af.
            // Records are face index u16 LE, grid X u8, grid Y u8.
            if (candidates.size() != 509U ||
                objective_candidate_record_fnv1a64(candidates) !=
                    0x253e444db1d50defULL) {
                std::cerr << "FAIL: original world 41 ordered candidate records\n";
                return 1;
            }
            const auto index = mcr::simulation::fun_objective_candidate_index(
                (0xd7ebc3ecU >> 16U) & 0x7fffU, 509U);
            if (candidates.size() != 509U || !index || *index != 349U) {
                std::cerr << "FAIL: original world 41 candidate count/index\n";
                return 1;
            }
            const auto& c = candidates[*index];
            if (c.face_index != 340U || c.layer != 0 ||
                std::abs(c.position.x - 0.46875F) > 0.00001F ||
                std::abs(c.position.y - 2.34375F) > 0.00001F ||
                std::abs(c.position.z) > 0.00001F) {
                std::cerr << "FAIL: original world 41 objective candidate\n";
                return 1;
            }
        }
        if (resource == 41) {
            // Original run 20261203T175847Z-1858658: state immediately
            // after GetTickCount seeding; both pickup kinds precede the flag.
            std::uint32_t rng = 0x13a420e1U;
            const std::array cars{mcr::formats::AsphaltDuellCoursePoint{5.48264647F, -2.43921354F, 0.0F}};
            const auto items = mcr::simulation::initial_fun_pickups(world, cars, rng, false);
            constexpr std::array<std::array<float, 2>, 22> expected{{
                {-0.189075F,-2.648826F}, {-3.142380F,-0.547517F}, {2.267330F,-7.541651F},
                {-4.905548F,5.333737F}, {4.478693F,-3.781698F}, {-3.233996F,1.140961F},
                {-0.832122F,6.402475F}, {-3.898113F,2.574214F}, {-0.141361F,1.806046F},
                {2.560321F,0.384709F}, {5.039901F,-6.977005F}, {-5.412728F,2.802219F},
                {5.979260F,-5.001987F}, {-5.415234F,0.637779F}, {-0.167332F,7.940744F},
                {5.789282F,-5.993683F}, {0.193158F,2.943084F}, {3.347273F,-4.002418F},
                {-2.907593F,4.298751F}, {1.430476F,-4.540340F}, {2.033569F,4.457831F},
                {0.492787F,6.418032F}}};
            if (items.size() != expected.size() || rng != 0x6e259f61U) {
                std::cerr << "FAIL: original initial pickup count or RNG state: " << items.size()
                          << " state=" << std::hex << rng << std::dec << std::endl;
                return 1;
            }
            for (std::size_t i = 0; i < items.size(); ++i) {
                if (items[i].definition != (i < 11 ? 9 : 10) ||
                    std::abs(items[i].placement.position.x - expected[i][0]) > 0.001F ||
                    std::abs(items[i].placement.position.y - expected[i][1]) > 0.001F) {
                    std::cerr << "FAIL: original initial pickup sequence at " << i << std::endl;
                    return 1;
                }
            }
            mcr::simulation::OriginalVehicleState car;
            car.pos_x = cars[0].x; car.pos_y = cars[0].y; car.pos_z = cars[0].z;
            mcr::simulation::OriginalVehicleParameters parameters;
            mcr::simulation::FunModeSession session({mcr::simulation::FunMode::capture_flag,
                mcr::simulation::FunLimitKind::score, 10, 1});
            mcr::simulation::FunFlagWorld flag(candidates, std::nullopt, 1U);
            flag.use_shared_rng(rng);
            const std::array vehicles{mcr::simulation::FunFlagVehicle{&car, &parameters, 0.1F}};
            flag.update(session, vehicles);
            const auto placed = flag.ground_flag();
            if (!placed || rng != 0x922e84a0U || placed->face_index != 233U ||
                std::abs(placed->position.x + 0.9375F) > 0.00001F ||
                std::abs(placed->position.y + 5.15625F) > 0.00001F) {
                std::cerr << "FAIL: shared original pickup and flag sequence" << std::endl;
                return 1;
            }
            std::uint32_t other_rng = 0x13a420e2U;
            const auto other_items = mcr::simulation::initial_fun_pickups(world, cars, other_rng, false);
            if (other_items.empty() ||
                (other_items.front().placement.position.x == items.front().placement.position.x &&
                 other_items.front().placement.position.y == items.front().placement.position.y)) {
                std::cerr << "FAIL: changing the initial seed did not change pickup selection" << std::endl;
                return 1;
            }
            std::uint32_t keep_rng = 0x13a420e1U;
            const auto keep_items = mcr::simulation::initial_fun_pickups(world, cars, keep_rng, true);
            if (keep_items.size() != mcr::simulation::initial_fun_refill_count(world, true) ||
                std::any_of(keep_items.begin(), keep_items.end(),
                            [](const auto& item) { return item.definition != 10U; })) {
                std::cerr << "FAIL: Keep initializes only ammunition pickups" << std::endl;
                return 1;
            }
            mcr::simulation::FunRefillWorld pickups(world);
            std::uint32_t pickup_rng = 0x13a420e1U;
            pickups.initialize_original(cars, pickup_rng, false);
            const auto repair = pickups.objects().front().placement.position;
            car.pos_x = repair.x; car.pos_y = repair.y; car.pos_z = repair.z;
            car.current_health = 20; car.max_health = 60;
            mcr::simulation::FunRefillState equipment;
            if (pickups.update(car, parameters, equipment, pickup_rng) != 1U ||
                car.current_health != 60 || pickups.armor_collected() != 1U ||
                pickups.objects().size() != 22U) {
                std::cerr << "FAIL: prepared repair contact and replacement" << std::endl;
                return 1;
            }
        }
        // Original Laser edge hook: 20261203T141642Z-1513263, ticks 545/547.
        if (resource == 41) {
            for (const auto& shot : std::array<std::array<float, 4>, 2>{{
                    {{5.5126467F, -0.3000008F, -0.2500008F, -0.2752561F}},
                    {{5.4526463F, -0.2000008F, -0.1500008F, -0.1753459F}}}}) {
                const auto contact = mcr::simulation::find_fun_projectile_edge_contact(
                    world, {shot[0], shot[1], 0.04F}, {shot[0], shot[2], 0.04F}, 0);
                if (!contact || std::abs(contact->position.y - shot[3]) > 0.00002F) {
                    std::cerr << "FAIL: original world 41 Laser edge intersection" << std::endl;
                    return 1;
                }
            }
        }
        // Combined original trajectory: tick 504 snapshots through edge hits
        // at ticks 545 and 547, isolated run 20261203T141642Z-1513263.
        if (resource == 41) {
            mcr::simulation::OriginalVehicleState car{};
            car.pos_x = 5.482646469201176;
            car.pos_y = -2.4392135366797447;
            car.yaw = 1.5707963705062866;
            const auto muzzle = mcr::simulation::fun_weapon_muzzle(car, 0.0892138705F);
            auto shots = mcr::simulation::spawn_fun_straight_projectiles(
                muzzle.origin, muzzle.lateral_reference, muzzle.direction, 0.06F, 6.0F, 2U);
            if (shots.size() != 2U) return 1;
            for (std::size_t index = 0; index < shots.size(); ++index) {
                bool hit = false;
                for (int tick = 504; tick <= 547; ++tick) {
                    const auto prior = shots[index].position;
                    mcr::simulation::advance_fun_projectile(shots[index]);
                    const auto edge = mcr::simulation::find_fun_projectile_edge_contact(
                        world, prior, shots[index].position, 0);
                    if (edge) {
                        const int expected_tick = index == 0 ? 547 : 545;
                        if (tick != expected_tick) {
                            std::cerr << "FAIL: Laser edge impact tick" << std::endl;
                            return 1;
                        }
                        hit = true;
                        break;
                    }
                }
                if (!hit) {
                    std::cerr << "FAIL: Laser edge impact missing" << std::endl;
                    return 1;
                }
            }
        }
        if (resource == 41) {
            mcr::simulation::OriginalVehicleState car{};
            car.pos_x = 5.482646469201176;
            car.pos_y = -2.4392135366797447;
            car.yaw = 1.5707963705062866;
            mcr::simulation::FunRefillState equipment{};
            equipment.front[0] = {1U, 1U, 1U};
            mcr::simulation::FunFrontProjectileWorld lasers(world);
            lasers.reset({4, -1, -1});
            for (int tick = 504; tick <= 547; ++tick) {
                lasers.update(car, mcr::simulation::OriginalVehicleParameters{}, 0.0892138705F, equipment,
                              {true, false, false}, {tick == 504, false, false});
                const std::size_t expected = tick < 545 ? 2U : tick < 547 ? 1U : 0U;
                if (lasers.shots().size() != expected || equipment.front[0].remaining != 0U) {
                    std::cerr << "FAIL: original Laser firing, ammunition or edge lifetime" << std::endl;
                    return 1;
                }
                if (tick <= 544) {
                    for (const auto& shot : lasers.shots()) {
                        if (shot.layer != 0 || std::abs(shot.ground_height) > 0.00001F ||
                            shot.lifetime != 32767 - (tick - 503)) {
                            std::cerr << "FAIL: original Laser ground, layer or timer" << std::endl;
                            return 1;
                        }
                    }
                }
            }
        }
        // Prepared original self-hit run 20261203T143452Z-1537480:
        // both Laser shots hit the relocated owner at tick 520, 60 -> 20 HP.
        if (resource == 41) for (bool shield : {false, true}) {
            mcr::simulation::OriginalVehicleState car{};
            car.pos_x = 5.482646469201176;
            car.pos_y = -2.4392135366797447;
            car.yaw = 1.570796327;
            car.forward_x = -2.0510342851735343e-10;
            car.forward_y = 1.0;
            car.current_health = 60;
            mcr::simulation::OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            mcr::simulation::FunRefillState equipment{};
            equipment.front[0] = {1U, 1U, 1U};
            equipment.special_remaining = shield ? 1U : 0U;
            mcr::simulation::FunFrontProjectileWorld lasers(world);
            lasers.reset({4, -1, -1});
            for (int tick = 504; tick <= 520; ++tick) {
                if (tick == 520) {
                    car.pos_x = 5.482646255493164;
                    car.pos_y = -1.4900004291534423;
                }
                lasers.update(car, params, 0.0892138705F, equipment,
                              {true, false, false}, {tick == 504, false, false});
                if (tick < 520 && (car.current_health != 60 || lasers.shots().size() != 2U)) {
                    std::cerr << "FAIL: original Laser owner immunity" << std::endl;
                    return 1;
                }
            }
            if (car.current_health != (shield ? 40 : 20) ||
                equipment.special_remaining != 0U || !lasers.shots().empty()) {
                std::cerr << "FAIL: original prepared Laser self-hit" << std::endl;
                return 1;
            }
        }
        // Prepared two-participant original run 20261203T144930Z-1557341.
        // Only the victim pose/health is injected; the native target is an
        // explicit test fixture, not an ordinary opponent or network player.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState owner{};
            owner.pos_x = 5.482646469201176; owner.pos_y = -2.4392135366797447;
            owner.yaw = 1.570796327; owner.forward_x = -2.0510342851735343e-10;
            owner.forward_y = 1.0; owner.current_health = owner.max_health = 60;
            auto victim = owner;
            victim.current_health = 30;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{}, victim_equipment{};
            equipment.front[0] = {1U, 1U, 1U};
            FunFrontProjectileWorld lasers(world);
            lasers.reset({4, -1, -1});
            FunVehicleLifecycle lifecycle(victim, world);
            FunCombatAttribution combat(2U);
            FunModeSession match({FunMode::deathmatch, FunLimitKind::score, 10, 2});
            for (int tick = 1; tick <= 503; ++tick) match.tick();
            for (int tick = 504; tick <= 640; ++tick) {
                const bool active_before_step = victim.car_active;
                (void)lifecycle.pre_step(victim);
                if (!active_before_step && victim.car_active) combat.clear(1U);
                if (tick == 520) {
                    victim.pos_x = 5.482646255493164;
                    victim.pos_y = -1.4900004291534423;
                }
                const std::array targets{FunFrontProjectileWorld::Target{
                    &victim, &params, &victim_equipment, 1U}};
                lasers.update(owner, params, 0.0892138705F, equipment,
                              {true, false, false}, {tick == 504, false, false}, targets);
                combat.observe(lasers.hits());
                const bool was_active = victim.car_active;
                lifecycle.post_step(victim);
                if (was_active && !victim.car_active)
                    combat.destroyed(1U, match, true); // fixture meets observed guards
                match.tick();
                if (tick == 520 && (owner.current_health != 60 || victim.current_health != -10 ||
                    victim.car_active || match.score(0) != 1 || match.score(1) != 0 ||
                    match.combat_result(0, 1) != 1 ||
                    combat.source(1U) != 0U || lasers.hits().size() != 2U ||
                    !lasers.hits()[1].crossed_death_threshold)) {
                    std::cerr << "FAIL: prepared original duel damage and score" << std::endl;
                    return 1;
                }
            }
            if (!victim.car_active || victim.current_health != 60 || match.score(0) != 1 ||
                combat.source(1U).has_value()) {
                std::cerr << "FAIL: prepared original duel respawn" << std::endl;
                return 1;
            }
        }
        // Machine-gun original fire trace, bought in the isolated frontend.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState car{};
            car.pos_x = 5.482646469201176; car.pos_y = -2.4392135366797447;
            car.yaw = 1.570796327; car.forward_x = -2.0510342851735343e-10;
            car.forward_y = 1.0; car.current_health = 60;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{};
            equipment.front[0] = {1U, 10U, 10U};
            FunFrontProjectileWorld gun(world);
            gun.reset({0, -1, -1});
            for (int tick = 1; tick <= 528; ++tick) {
                const bool held = tick >= 504;
                gun.update(car, params, 0.0892138705F, equipment,
                           {held, false, false}, {tick == 504, false, false});
                if (tick == 504 || tick == 505 || tick == 510 || tick == 528) {
                    const auto shots = gun.shots();
                    const std::size_t expected_count = tick == 528 ? 2U : 1U;
                    const float expected_y = tick == 504 ? -2.27499962F :
                        tick == 505 ? -2.19999957F : tick == 510 ? -1.82499933F : -0.47499895F;
                    if (shots.size() != expected_count ||
                        std::abs(shots[0].motion.position.y - expected_y) > 0.00002F ||
                        shots[0].owner_immunity != (tick == 504 ? 1U : 0U) ||
                        equipment.front[0].remaining != (tick == 528 ? 8U : 9U)) {
                        std::cerr << "FAIL: original machine-gun trace at tick " << tick << std::endl;
                        return 1;
                    }
                }
            }
        }
        // Prepared original machine-gun self-hit: the projectile owner is
        // moved into the shot path at tick 520, without changing health.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState car{};
            car.pos_x = 5.482646469201176; car.pos_y = -2.4392135366797447;
            car.yaw = 1.570796327; car.forward_x = -2.0510342851735343e-10;
            car.forward_y = 1.0; car.current_health = 60;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{};
            equipment.front[0] = {1U, 10U, 10U};
            FunFrontProjectileWorld gun(world);
            gun.reset({0, -1, -1});
            for (int tick = 1; tick <= 520; ++tick) {
                if (tick == 520) {
                    car.pos_x = 5.482646465301514;
                    car.pos_y = -1.089998903274536;
                }
                const bool held = tick >= 504;
                gun.update(car, params, 0.0892138705F, equipment,
                           {held, false, false}, {tick == 504, false, false});
            }
            if (car.current_health != 54 || !gun.shots().empty() || gun.hits().size() != 1U ||
                gun.hits()[0].attacker != 0U || gun.hits()[0].victim != 0U) {
                std::cerr << "FAIL: original prepared machine-gun hit" << std::endl;
                return 1;
            }
        }
        // World 41 object 21 in original snapshot 20261203T134817Z-1476270.
        // Seed is reconstructed by reversing the sampled RNG state five calls.
        if (resource == 41) {
            if (mcr::simulation::initial_fun_refill_count(world, false) != 11U) {
                std::cerr << "FAIL: original world 41 refill count\n";
                return 1;
            }
            std::uint32_t rng = 1974521056U;
            const auto pickup = mcr::simulation::place_fun_refill(world, {}, rng);
            if (!pickup || pickup->face_index != 391U ||
                std::abs(pickup->position.x - 5.9310417F) > 0.0001F ||
                std::abs(pickup->position.y + 5.1698823F) > 0.0001F ||
                std::abs(pickup->position.z) > 0.0001F) {
                std::cerr << "FAIL: original world 41 refill placement\n";
                return 1;
            }
        }
        if (candidates.empty()) {
            std::cerr << "FAIL: no objective candidates on course " << resource << '\n';
            return 1;
        }
        for (const auto& candidate : candidates) {
            if (candidate.face_index >= world.face_count() || candidate.grid_x >= 64 ||
                candidate.grid_y >= 64 || !std::isfinite(candidate.position.x) ||
                !std::isfinite(candidate.position.y) || !std::isfinite(candidate.position.z)) {
                std::cerr << "FAIL: invalid candidate on course " << resource << '\n';
                return 1;
            }
        }
        std::cout << "course=" << resource << " candidates=" << candidates.size() << '\n';
    }
}

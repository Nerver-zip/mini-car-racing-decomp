#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"
#include "mcr/simulation/fun_initial_pickups.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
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
        if (resource == 41U) {
            // Natural Keep run 20261204T033223Z-2684979: replay the inactive
            // interval and first active physics update, starting from tick 4367.
            // Original wheel anchors were not traced; coincident anchors at the
            // recorded pose select the relevant world-41 face candidates here.
            mcr::simulation::OriginalVehicleState dead{};
            dead.car_active = false;
            dead.pos_x = -1.3378244014159721; dead.pos_y = 1.4435441673772615;
            dead.vel_x = 0.21457532048225403; dead.vel_y = -0.9938141107559204;
            dead.forward_x = 0.43514404954226005; dead.forward_y = 0.9003608477427054;
            dead.yaw = 13.686968679667679; dead.speed = 1.965768814086914;
            dead.face_id = 6; dead.current_health = -5;
            for (auto& anchor : dead.wheel_positions) anchor = {dead.pos_x, dead.pos_y, 0.0};
            mcr::simulation::OriginalVehicleParameters p{};
            p.bounding_radius = 0.0452568382F; p.aspect_scale = 0.5072847605F;
            p.nominal_speed = 2.2477452754974365F;
            dead.tick = 4367U;
            dead.respawn_timer = 120;
            dead.max_health = 60;
            mcr::simulation::FunVehicleLifecycle death_lifecycle(dead, world);
            struct Expected { double x, y, vx, vy; int health; };
            // Independent telemetry snapshots for ticks 4368..4387. From
            // 4388 through 4486 the original's XY, velocity and health remain
            // identical to tick 4387; activation occurs at tick 4487.
            constexpr std::array<Expected, 20> observed{{
                {-1.3382062185294623, 1.4410348190331437, 0.4954497516155243, 0.8761666417121887, -5},
                {-1.3383877769334633, 1.4398415959073088, 0.11103623360395432, -0.5142691135406494, -7},
                {-1.3384741138959573, 1.439274178701373, 0.2563802897930145, 0.45339012145996094, -7},
                {-1.3385151663903399, 1.4390043767329406, 0.05745788291096687, -0.2661188542842865, -7},
                {-1.3385346906737872, 1.4388760607758826, 0.1326691061258316, 0.23461578786373138, -7},
                {-1.3385439683649198, 1.4388150866653504, 0.029732730239629745, -0.13770852982997894, -7},
                {-1.3385483841765384, 1.4387860654047202, 0.06865227222442627, 0.12140665203332901, -7},
                {-1.3385504788859763, 1.4387722987204263, 0.015385786071419716, -0.07126003503799438, -7},
                {-1.338551480288941, 1.4387657173761692, 0.03552548214793205, 0.0628243014216423, -7},
                {-1.3385519577348939, 1.438762579544436, 0.007961674593389034, -0.0368749275803566, -7},
                {-1.338552178525628, 1.4387611284814046, 0.018383370712399483, 0.032509688287973404, -7},
                {-1.338552284437861, 1.4387604324130976, 0.004119931720197201, -0.019081667065620422, -7},
                {-1.3385523348722776, 1.438760100951999, 0.009512844495475292, 0.016822785139083862, -7},
                {-1.3385523567271915, 1.4387599573188563, 0.002131941495463252, -0.009874189272522926, -7},
                {-1.338552368495222, 1.4387598799779333, 0.004922611638903618, 0.00870528630912304, -7},
                {-1.3385523802632526, 1.4387598026370103, 0.001103215734474361, -0.005109596531838179, -7},
                {-1.3385523830651656, 1.4387597842225048, 0.002547304145991802, 0.004504724405705929, -7},
                {-1.3385523858670785, 1.4387597658079994, 0.0005708809476345778, -0.0026440629735589027, -7},
                {-1.3385523886689914, 1.4387597473934939, 0.0013181534595787525, 0.0023310596588999033, -7},
                {-1.3385523914709043, 1.4387597289789884, 0.0002954137744382024, -0.0013682232238352299, -7},
            }};
            for (int tick = 4368; tick <= 4486; ++tick) {
                const auto& expected = observed[std::min(tick - 4368, 19)];
                if (death_lifecycle.pre_step(dead) ||
                    !mcr::simulation::step_inactive_original_barriers(dead, p, world) ||
                    dead.car_active || std::abs(dead.pos_x - expected.x) > 1e-6 ||
                    std::abs(dead.pos_y - expected.y) > 1e-6 ||
                    std::abs(dead.vel_x - expected.vx) > 1e-6 ||
                    std::abs(dead.vel_y - expected.vy) > 1e-6 ||
                    dead.current_health != expected.health) {
                    std::cerr << "FAIL: natural world-41 inactive sample " << tick << '\n';
                    return 1;
                }
                ++dead.tick; // Native drive loop's inactive tick bookkeeping.
            }
            // The original's tick-4487 row is post-activation and post-physics.
            if (!death_lifecycle.pre_step(dead) || !dead.car_active ||
                !mcr::simulation::step_original_vehicle(dead, {}, p, world) ||
                std::abs(dead.pos_x - (-1.3385523914709043)) > 1e-6 ||
                std::abs(dead.pos_y - 1.4387597289789884) > 1e-6 ||
                std::abs(dead.pos_z - 0.1997916696386205) > 1e-6 ||
                std::abs(dead.yaw - 1.1205729656967773) > 1e-6 ||
                std::abs(dead.pitch - 0.003926990553736687) > 1e-6 ||
                dead.current_health != 60) {
                std::cerr << "FAIL: natural world-41 post-physics respawn sample\n";
                return 1;
            }
        }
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
        // Ordered compact records captured at FUN_0044d300 from one isolated,
        // hash-pinned original Capture session on each Fun world, 41-51.
        constexpr std::array<std::size_t, 11> original_counts{
            509U, 617U, 760U, 511U, 621U, 619U, 847U, 645U, 349U, 567U, 336U};
        constexpr std::array<std::uint64_t, 11> original_fnv1a64{
            0x253e444db1d50defULL, 0xebded5d39158dbd7ULL,
            0xfbbff5c41b6d3629ULL, 0x54845326da03d3a2ULL,
            0x8fc65b059e82af7cULL, 0x4f266c33adc6a232ULL,
            0xd96da8cd2754fdc4ULL, 0x1ee171bfdde264c5ULL,
            0x6afc94d26f76e9abULL, 0x94e8c0776dae6b56ULL,
            0x0211d62c89012b5eULL};
        const auto objective_world_index = resource - 41U;
        if (candidates.size() != original_counts[objective_world_index] ||
            objective_candidate_record_fnv1a64(candidates) !=
                original_fnv1a64[objective_world_index]) {
            std::cerr << "FAIL: original ordered objective records on world "
                      << resource << '\n';
            return 1;
        }
        // Process-level gameplay RNG lifecycle (GOAL 6). A plain-state reference
        // replays the same draws; the native FunGameplayRng path must match it for
        // launch, match 1, match 2 after finish, an in-race restart and a Keep
        // switch, with no reseed at any of those boundaries.
        if (resource == 41) {
            using namespace mcr::simulation;
            const std::array cars{mcr::formats::AsphaltDuellCoursePoint{5.48264647F, -2.43921354F, 0.0F}};
            OriginalVehicleState car{};
            car.pos_x = cars[0].x; car.pos_y = cars[0].y; car.pos_z = cars[0].z;
            OriginalVehicleParameters parameters{};
            // Seed value from the verified GetTickCount transition on world 42 above.
            constexpr std::uint32_t launch_seed = 707727802U;
            struct MatchResult {
                std::vector<FunInitialPickup> pickups;
                std::optional<FunObjectiveCandidate> flag;
            };
            // One match: the pickup set is drawn before the flag, both from the
            // same stream. The session is discarded afterwards (finish/cancel).
            const auto run_match = [&](std::uint32_t& rng, bool keep_flag) {
                FunRefillWorld refill(world);
                refill.initialize_original(cars, rng, keep_flag);
                FunModeSession session({keep_flag ? FunMode::keep_flag : FunMode::capture_flag,
                    FunLimitKind::score, 10, 1});
                FunFlagWorld flag(candidates, std::nullopt, 0U);
                flag.use_shared_rng(rng);
                const std::array vehicles{FunFlagVehicle{&car, &parameters, 0.1F}};
                flag.update(session, vehicles);
                return MatchResult{refill.objects(), flag.ground_flag()};
            };
            const auto same_match = [](const MatchResult& a, const MatchResult& b) {
                if (a.pickups.size() != b.pickups.size() || a.flag.has_value() != b.flag.has_value())
                    return false;
                for (std::size_t i = 0; i < a.pickups.size(); ++i) {
                    const auto& p = a.pickups[i].placement;
                    const auto& q = b.pickups[i].placement;
                    if (a.pickups[i].definition != b.pickups[i].definition ||
                        p.face_index != q.face_index || p.position.x != q.position.x ||
                        p.position.y != q.position.y || p.position.z != q.position.z)
                        return false;
                }
                return !a.flag || (a.flag->face_index == b.flag->face_index &&
                    a.flag->position.x == b.flag->position.x &&
                    a.flag->position.y == b.flag->position.y &&
                    a.flag->position.z == b.flag->position.z);
            };

            // Reference: the launch seed is advanced exactly once, then each match
            // continues the plain state.
            std::uint32_t reference = launch_seed;
            (void)next_fun_objective_random(reference);
            const auto reference_match1 = run_match(reference, false);
            const auto reference_after_match1 = reference;
            const auto reference_match2 = run_match(reference, false);
            const auto reference_restart = run_match(reference, false);
            const auto reference_keep = run_match(reference, true);

            // Native path: the process-level state is seeded once. Calls that a
            // later per-race setup would make must be no-ops.
            FunGameplayRng process;
            process.seed_once(launch_seed);
            const auto native_match1 = run_match(process.state(), false);
            if (process.state_value() != reference_after_match1 ||
                !same_match(native_match1, reference_match1)) {
                std::cerr << "FAIL: launch and first match do not follow the seed-once stream\n";
                return 1;
            }
            process.seed_once(0xdeadbeefU); // Per-race setup: must not reseed.
            const auto native_match2 = run_match(process.state(), false);
            // Sensitivity: a reseed per match would reproduce match 1 instead.
            std::uint32_t reseeded = launch_seed;
            (void)next_fun_objective_random(reseeded);
            const auto reseed_per_match = run_match(reseeded, false);
            if (!same_match(native_match2, reference_match2) ||
                same_match(native_match2, reseed_per_match) ||
                !same_match(reseed_per_match, reference_match1)) {
                std::cerr << "FAIL: second match did not continue the first match's end state\n";
                return 1;
            }
            process.seed_once(0xdeadbeefU); // In-race restart: must not reseed.
            const auto native_restart = run_match(process.state(), false);
            if (!same_match(native_restart, reference_restart)) {
                std::cerr << "FAIL: in-session restart did not continue the stream\n";
                return 1;
            }
            process.seed_once(0xdeadbeefU); // Mode switch to Keep: same process state.
            const auto native_keep = run_match(process.state(), true);
            // The reference state now sits after all four reference matches.
            if (!same_match(native_keep, reference_keep) ||
                process.state_value() != reference) {
                std::cerr << "FAIL: Keep mode switch did not continue the process stream\n";
                return 1;
            }
        }
        // Isolated original CTF run 20261203T130811Z-1411420: the
        // first observed RNG word scales to index 349 for 509 candidates.
        if (resource == 41) {
            const auto index = mcr::simulation::fun_objective_candidate_index(
                (0xd7ebc3ecU >> 16U) & 0x7fffU, 509U);
            if (!index || *index != 349U) {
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

            // Natural Keep run 20261204T033223Z-2684979 recorded one global
            // RNG transition as the coordinator cleared the dead carrier and
            // replaced the objective (pre-state 0x224b194a, post-state
            // 0xd7dafae5). Replaying that sampled transition with the real
            // ordered world-41 candidates selects record 349 at the observed
            // XYZ. The vehicle pose is the captured tick-4368 snapshot; this
            // checks the replacement sample, not the route or damage path.
            constexpr std::uint32_t keep_loss_rng_before = 0x224b194aU;
            constexpr std::uint32_t keep_loss_rng_after = 0xd7dafae5U;
            std::uint32_t expected_keep_loss_rng = keep_loss_rng_before;
            const auto keep_loss_draw =
                mcr::simulation::next_fun_objective_random(expected_keep_loss_rng);
            const auto keep_loss_index =
                mcr::simulation::fun_objective_candidate_index(
                    keep_loss_draw, candidates.size());
            std::uint32_t keep_loss_rng = keep_loss_rng_before;
            mcr::simulation::FunModeSession keep_loss_session({
                mcr::simulation::FunMode::keep_flag,
                mcr::simulation::FunLimitKind::score, 100, 1});
            keep_loss_session.flag_acquired(0U);
            mcr::simulation::FunFlagWorld keep_loss_world(candidates, std::nullopt, 0U);
            keep_loss_world.use_shared_rng(keep_loss_rng);
            mcr::simulation::OriginalVehicleState lost_car;
            lost_car.car_active = false;
            lost_car.pos_x = -1.338206219;
            lost_car.pos_y = 1.441034819;
            lost_car.pos_z = 0.0;
            mcr::simulation::OriginalVehicleParameters lost_parameters;
            const std::array lost_vehicles{
                mcr::simulation::FunFlagVehicle{&lost_car, &lost_parameters, 0.0F}};
            keep_loss_world.update(keep_loss_session, lost_vehicles);
            keep_loss_session.tick();
            keep_loss_world.update(keep_loss_session, lost_vehicles);
            const auto replacement = keep_loss_world.ground_flag();
            if (keep_loss_draw != 22490U || !keep_loss_index ||
                *keep_loss_index != 349U || keep_loss_rng != keep_loss_rng_after ||
                keep_loss_session.carrier() || keep_loss_session.score(0U) != 1 ||
                !replacement || replacement->face_index != 340U ||
                replacement->grid_x != 33U || replacement->grid_y != 37U ||
                replacement->layer != 0 ||
                std::abs(replacement->position.x - 0.46875F) > 0.00001F ||
                std::abs(replacement->position.y - 2.34375F) > 0.00001F ||
                std::abs(replacement->position.z) > 0.00001F) {
                std::cerr << "FAIL: natural world 41 Keep-loss replacement draw"
                          << " draw=" << keep_loss_draw
                          << " index=" << (keep_loss_index ? *keep_loss_index : 999999U)
                          << " state=0x" << std::hex << keep_loss_rng << std::dec
                          << " carrier=" << keep_loss_session.carrier().has_value()
                          << " score=" << keep_loss_session.score(0U)
                          << " placed=" << replacement.has_value();
                const auto& first_pick = candidates[349U];
                const double first_dx = first_pick.position.x - lost_car.pos_x;
                const double first_dy = first_pick.position.y - lost_car.pos_y;
                const double first_dz = first_pick.position.z - lost_car.pos_z;
                std::cerr << " first=" << first_pick.position.x << ','
                          << first_pick.position.y << ',' << first_pick.position.z
                          << " car=" << lost_car.pos_x << ',' << lost_car.pos_y << ','
                          << lost_car.pos_z << " d2=" << first_dx * first_dx + first_dy * first_dy
                          << " dz=" << first_dz;
                if (replacement) {
                    std::cerr << " face=" << replacement->face_index
                              << " grid=" << static_cast<unsigned>(replacement->grid_x)
                              << ',' << static_cast<unsigned>(replacement->grid_y)
                              << " layer=" << static_cast<int>(replacement->layer)
                              << " xyz=" << replacement->position.x << ','
                              << replacement->position.y << ','
                              << replacement->position.z;
                }
                std::cerr << '\n';
                return 1;
            }
        }
        // Original isolated CTF run 20261204T061450Z-2859540: its captured
        // initial object pool and RNG trace cover all 28 pickups before the
        // first flag draw.
        if (resource == 42) {
            constexpr std::array<mcr::formats::AsphaltDuellCoursePoint, 28> original_pickups{{
                {-8.08211708F, -4.13547134F, -0.25F}, {2.50913525F, -6.47748566F, -0.25F},
                {-4.15795803F, -7.62889051F, -0.25F}, {-8.5017004F, 4.0329504F, 0.25F},
                {-3.89787817F, 6.82953405F, 0.25F}, {2.48046136F, -0.202779636F, 0.0F},
                {8.26109505F, 7.10184765F, 0.25F}, {-7.15191984F, -3.47896194F, -0.25F},
                {-5.30744362F, 2.02113962F, 0.131407917F}, {-7.77679968F, 2.61424851F, 0.25F},
                {5.25570774F, 7.44910955F, 0.25F}, {7.8718133F, -5.27856779F, -0.25F},
                {-4.24107122F, -3.36018252F, 0.0F}, {-3.72904873F, 7.92946672F, 0.25F},
                {-6.48430014F, 3.76941466F, 0.25999999F}, {-7.29063129F, -7.81871796F, -0.239999995F},
                {6.64740515F, 4.45794249F, 0.25999999F}, {-8.56335926F, 5.65416002F, 0.25999999F},
                {-4.848598F, 7.35931158F, 0.25999999F}, {-4.62425852F, 2.86590242F, 0.0105816573F},
                {-2.67951655F, -5.08938742F, 0.00433743279F}, {-2.9343977F, 6.10393858F, 0.25999999F},
                {-7.54544067F, -5.79897928F, -0.239999995F}, {7.92119837F, 2.87853765F, 0.25999999F},
                {7.54291773F, -7.58852005F, -0.239999995F}, {3.0771625F, -1.50416374F, 0.00999999978F},
                {2.84405851F, -5.32146978F, -0.0287455339F}, {5.11415052F, -3.60139656F, -0.0522996634F}}};
            std::uint32_t shared_rng = 707727802U;
            (void)mcr::simulation::next_fun_objective_random(shared_rng);
            if (shared_rng != 0x377cd195U) {
                std::cerr << "FAIL: original world 42 GetTickCount seed transition\n";
                return 1;
            }
            const std::array car_positions{mcr::formats::AsphaltDuellCoursePoint{
                0.076133F, 2.353677F, 0.0F}};
            const auto pickups = mcr::simulation::initial_fun_pickups(
                world, car_positions, shared_rng, false);
            if (pickups.size() != original_pickups.size() || shared_rng != 0x0db24f69U) {
                std::cerr << "FAIL: original world 42 pickup count or pre-flag RNG state\n";
                return 1;
            }
            for (std::size_t i = 0; i < pickups.size(); ++i) {
                const auto definition = i < 14U ? 9U : 10U;
                const float object_z = pickups[i].placement.position.z +
                    (definition == 10U ? 0.01F : 0.0F);
                if (pickups[i].definition != definition ||
                    std::abs(pickups[i].placement.position.x - original_pickups[i].x) > 0.001F ||
                    std::abs(pickups[i].placement.position.y - original_pickups[i].y) > 0.001F ||
                    std::abs(object_z - original_pickups[i].z) > 0.001F) {
                    std::cerr << "FAIL: original world 42 initial pickup sequence at " << i << '\n';
                    return 1;
                }
            }
            std::uint32_t recurrence_state = shared_rng;
            if (mcr::simulation::next_fun_objective_random(recurrence_state) != 8802U ||
                recurrence_state != 0x22629488U) {
                std::cerr << "FAIL: original world 42 flag RNG transition\n";
                return 1;
            }
            mcr::simulation::FunModeSession session({mcr::simulation::FunMode::capture_flag,
                mcr::simulation::FunLimitKind::score, 10, 1});
            mcr::simulation::FunFlagWorld flag(candidates, std::nullopt, 0U);
            flag.use_shared_rng(shared_rng);
            mcr::simulation::OriginalVehicleState car;
            car.car_active = true;
            car.pos_x = car_positions[0].x;
            car.pos_y = car_positions[0].y;
            car.pos_z = car_positions[0].z;
            mcr::simulation::OriginalVehicleParameters parameters;
            const std::array vehicles{mcr::simulation::FunFlagVehicle{&car, &parameters, 0.1F}};
            flag.update(session, vehicles);
            const auto placed = flag.ground_flag();
            if (!placed || shared_rng != 0x22629488U || placed->face_index != 9U ||
                placed->grid_x != 38U || placed->grid_y != 24U ||
                std::abs(placed->position.x - 2.8125F) > 0.00001F ||
                std::abs(placed->position.y + 3.75F) > 0.00001F ||
                std::abs(placed->position.z) > 0.00001F) {
                std::cerr << "FAIL: original world 42 shared-RNG objective selection\n";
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
            // Original prepared repair contact, 20261203T181114Z-1879322:
            // four FUN_00422e00 draws, with no additional retry in the trace.
            std::uint32_t replacement_rng = 0xb92e4cfbU;
            const std::array replacement_car{mcr::formats::AsphaltDuellCoursePoint{
                -3.618713855743408F, 6.09438943862915F, 0.0F}};
            const auto replacement = mcr::simulation::place_fun_refill(
                world, replacement_car, replacement_rng);
            if (!replacement || replacement_rng != 0x763eec2fU) {
                std::cerr << "FAIL: prepared original repair replacement RNG sequence" << std::endl;
                return 1;
            }
        }
        // Prepared cluster expiry, original run 20261206T135237Z-1582052.
        // The compact original trace captures the first two of eight slots.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState owner{};
            owner.pos_x = 5.482646469201176;
            owner.pos_y = -2.4392135366797447;
            owner.forward_x = -2.0510342851735343e-10;
            owner.forward_y = 1.0;
            owner.current_health = 60;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{};
            FunFrontProjectileWorld fragments(world);
            fragments.reset({-1, -1, -1});
            fragments.spawn_cluster({5.482646465F, -2.439213514F, 0.01F});
            struct Sample { int tick; float x0, y0, x1, y1; int immunity0, immunity1; };
            constexpr std::array<Sample, 5U> samples{{
                {613, 5.484313011F, -2.439213514F, 5.483825207F, -2.438035011F, 6, 6},
                {620, 5.495978832F, -2.439213514F, 5.492076397F, -2.429785490F, 6, 6},
                {630, 5.512644291F, -2.439213514F, 5.503863811F, -2.418000460F, 6, 6},
                {640, 5.529309750F, -2.439213514F, 5.515651226F, -2.406215429F, 6, 6},
                {649, 5.544308662F, -2.439213514F, 5.526259899F, -2.395608902F, 5, 6},
            }};
            for (int tick = 613; tick <= 649; ++tick) {
                fragments.update(owner, params, 0.0892138705F, equipment,
                                 {false, false, false}, {false, false, false});
                if (fragments.shots().size() != 8U) {
                    std::cerr << "FAIL: cluster projectile count tick=" << tick << '\n';
                    return 1;
                }
                for (const auto& sample : samples) {
                    if (sample.tick != tick) continue;
                    const auto shots = fragments.shots();
                    if (std::abs(shots[0].motion.position.x - sample.x0) > 0.00001F ||
                        std::abs(shots[0].motion.position.y - sample.y0) > 0.00001F ||
                        std::abs(shots[1].motion.position.x - sample.x1) > 0.00001F ||
                        std::abs(shots[1].motion.position.y - sample.y1) > 0.00001F ||
                        std::abs(shots[0].motion.position.z - 0.03F) > 0.000001F ||
                        std::abs(shots[1].motion.position.z - 0.03F) > 0.000001F ||
                        shots[0].lifetime != 360 - (tick - 612) ||
                        shots[1].lifetime != 360 - (tick - 612) ||
                        shots[0].owner_immunity != sample.immunity0 ||
                        shots[1].owner_immunity != sample.immunity1) {
                        std::cerr << "FAIL: cluster trajectory tick=" << tick
                                  << " slot0=" << shots[0].motion.position.x << ','
                                  << shots[0].motion.position.y << ',' << shots[0].motion.position.z
                                  << " immunity=" << static_cast<int>(shots[0].owner_immunity)
                                  << " slot1=" << shots[1].motion.position.x << ','
                                  << shots[1].motion.position.y << ',' << shots[1].motion.position.z
                                  << " immunity=" << static_cast<int>(shots[1].owner_immunity) << '\n';
                        return 1;
                    }
                }
            }
            for (int tick = 650; tick <= 660; ++tick)
                fragments.update(owner, params, 0.0892138705F, equipment,
                                 {false, false, false}, {false, false, false});
            if (fragments.shots().size() != 8U || fragments.shots()[0].owner_immunity != 0U ||
                std::abs(fragments.shots()[0].motion.position.x - 5.562640667F) > 0.00001F) {
                std::cerr << "FAIL: cluster pre-impact state at tick 660\n";
                return 1;
            }
            owner.pos_x = static_cast<double>(fragments.shots()[0].motion.position.x) + 0.06;
            owner.pos_y = fragments.shots()[0].motion.position.y;
            fragments.update(owner, params, 0.0892138705F, equipment,
                             {false, false, false}, {false, false, false});
            // D-29: the original's owner-contact predicate (FUN_0040a680) divides only
            // the previous point's lateral term by 1.3, so a shot whose current point is
            // 0.06 to the side of the owner's centre is not accepted. The earlier
            // expectation (one 40-damage hit at this placement) came from the symmetric
            // predicate; no original run observed an owner hit here, so this fixture now
            // asserts the verified outcome: no hit, full health, eight shots still flying.
            if (owner.current_health != 60 || fragments.shots().size() != 8U ||
                !fragments.hits().empty()) {
                std::cerr << "FAIL: prepared cluster self-impact health=" << owner.current_health
                          << " shots=" << fragments.shots().size()
                          << " hits=" << fragments.hits().size() << '\n';
                return 1;
            }
        }
        // Original cluster edge probe 20261206T141950Z-1619237: the shim
        // moved the already-created mine to Y=-0.34; the original handled
        // expiry, all eight shots and edge collisions on canonical world 41.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState owner{};
            owner.pos_x = 5.482646469201176;
            owner.pos_y = -2.4392135366797447;
            owner.forward_x = -2.0510342851735343e-10;
            owner.forward_y = 1.0;
            owner.current_health = 60;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{};
            FunFrontProjectileWorld fragments(world);
            fragments.reset({-1, -1, -1});
            fragments.spawn_cluster({5.482646465F, -0.34F, 0.01F});
            struct Sample { int tick, slot; float x, y, dx, dy; };
            constexpr std::array<Sample, 15U> samples{{
                {648, 1, 5.52508116F, -0.297573894F, 0.707106829F, 0.707106769F},
                {649, 1, 5.52348709F, -0.298060447F, -0.956440926F, -0.291925997F},
                {650, 1, 5.52189302F, -0.298547000F, -0.956440926F, -0.291925997F},
                {653, 0, 5.55097485F, -0.340000004F, 1.0F, 0.0F},
                {654, 0, 5.55019188F, -0.341471225F, -0.469883025F, -0.882728636F},
                {655, 0, 5.54940891F, -0.342942446F, -0.469883025F, -0.882728636F},
                {680, 2, 5.48264647F, -0.226666778F, 7.54979013e-8F, 1.0F},
                {681, 2, 5.48117542F, -0.225883633F, -0.882728696F, 0.469882965F},
                {682, 2, 5.47970438F, -0.225100487F, -0.882728696F, 0.469882965F},
                {700, 0, 5.51417542F, -0.409147412F, -0.469883025F, -0.882728636F},
                {700, 1, 5.44218969F, -0.322874635F, -0.956440926F, -0.291925997F},
                {700, 2, 5.45322561F, -0.211003870F, -0.882728696F, 0.469882965F},
                {719, 0, 5.49929905F, -0.437100619F, -0.469883025F, -0.882728636F},
                {719, 1, 5.41190243F, -0.332119137F, -0.956440926F, -0.291925997F},
                {719, 2, 5.42527580F, -0.196124107F, -0.882728696F, 0.469882965F},
            }};
            for (int tick = 613; tick <= 719; ++tick) {
                fragments.update(owner, params, 0.0892138705F, equipment,
                                 {false, false, false}, {false, false, false});
                if (fragments.shots().size() != 8U) {
                    std::cerr << "FAIL: cluster edge projectile count tick=" << tick << '\n';
                    return 1;
                }
                for (const auto& sample : samples) {
                    if (sample.tick != tick) continue;
                    const auto& shot = fragments.shots()[sample.slot];
                    if (std::abs(shot.motion.position.x - sample.x) > 0.00001F ||
                        std::abs(shot.motion.position.y - sample.y) > 0.00001F ||
                        std::abs(shot.motion.position.z - 0.03F) > 0.000001F ||
                        std::abs(shot.motion.direction.x - sample.dx) > 0.00001F ||
                        std::abs(shot.motion.direction.y - sample.dy) > 0.00001F ||
                        shot.lifetime != 360 - (tick - 612)) {
                        std::cerr << "FAIL: cluster edge tick=" << tick << " slot=" << sample.slot
                                  << " pos=" << shot.motion.position.x << ',' << shot.motion.position.y
                                  << ',' << shot.motion.position.z << " dir=" << shot.motion.direction.x
                                  << ',' << shot.motion.direction.y << " life=" << shot.lifetime << '\n';
                        return 1;
                    }
                }
            }
        }
        // Prepared original ID-3 self-impact, run 20261206T032112Z-993654.
        // Replay the shot against canonical world 41 before relocating the owner.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState owner{};
            owner.pos_x = 5.482646469201176;
            owner.pos_y = -2.4392135366797447;
            owner.yaw = 1.5707963705062866;
            owner.forward_x = std::cos(owner.yaw);
            owner.forward_y = std::sin(owner.yaw);
            owner.current_health = 60;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState ammo{};
            ammo.front[0] = {1U, 1U, 1U};
            FunFrontProjectileWorld missile(world);
            missile.reset({3, -1, -1});
            for (int tick = 504; tick <= 519; ++tick)
                missile.update(owner, params, 0.0892138705F, ammo,
                               {true, false, false}, {tick == 504, false, false});
            if (missile.shots().size() != 1U) {
                std::cerr << "FAIL: prepared Missile missing before impact\n";
                return 1;
            }
            const auto previous = missile.shots()[0].motion.position;
            if (std::abs(previous.x - 5.482646465F) > 0.00001F ||
                std::abs(previous.y - (-2.122221708F)) > 0.00001F ||
                std::abs(previous.z - 0.03F) > 0.000001F) {
                std::cerr << "FAIL: prepared Missile pre-impact XYZ mismatch\n";
                return 1;
            }
            owner.pos_x = static_cast<double>(previous.x);
            owner.pos_y = static_cast<double>(previous.y) + 0.06;
            missile.update(owner, params, 0.0892138705F, ammo,
                           {true, false, false}, {false, false, false});
            FunCombatAttribution attribution(1U);
            attribution.observe(missile.hits());
            if (owner.current_health != 20 || missile.hits().size() != 1U ||
                attribution.source(0U) != 0U || !missile.shots().empty() ||
                std::abs(owner.vel_y - 0.39949778725014623) > 0.00001) {
                std::cerr << "FAIL: prepared canonical Missile impact health=" << owner.current_health
                          << " hits=" << missile.hits().size() << " shots=" << missile.shots().size()
                          << " previous_z=" << previous.z << " vel_y=" << owner.vel_y << '\n';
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
        // Original ID-3 edge hook: run 20261204T184019Z-3383916, tick 570.
        // Start from the captured tick-504 projectile state and replay the
        // captured acceleration against the canonical world-41 face grid.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState owner{};
            owner.pos_x = 5.482646469201176;
            owner.pos_y = -2.4392135366797447;
            owner.yaw = 1.5707963705062866;
            owner.forward_x = std::cos(owner.yaw);
            owner.forward_y = std::sin(owner.yaw);
            FunRefillState ammunition{};
            ammunition.front[0] = {1U, 1U, 1U};
            FunFrontProjectileWorld original_ground_trace(world);
            original_ground_trace.reset({3, -1, -1});
            for (int tick = 504; tick <= 570; ++tick) {
                original_ground_trace.update(owner, OriginalVehicleParameters{}, 0.0892138705F,
                    ammunition, {true, false, false}, {tick == 504, false, false});
                if (tick == 570) {
                    if (!original_ground_trace.shots().empty()) {
                        std::cerr << "FAIL: original ID-3 edge expiry at tick 570\n";
                        return 1;
                    }
                    break;
                }
                if (original_ground_trace.shots().size() != 1U) {
                    std::cerr << "FAIL: original ID-3 trajectory ended at tick " << tick << '\n';
                    return 1;
                }
                const auto& shot = original_ground_trace.shots()[0];
                const auto expected_immunity = static_cast<std::uint8_t>(
                    tick < 510 ? 510 - tick : 0);
                const float expected_z = tick <= 510 ? 0.04F :
                    tick == 511 ? 0.0344444439F : 0.03F;
                if (std::abs(shot.motion.position.z - expected_z) > 0.000001F ||
                    shot.owner_immunity != expected_immunity) {
                    std::cerr << "FAIL: original ID-3 ground following at tick " << tick
                              << " z=" << shot.motion.position.z
                              << " immunity=" << static_cast<int>(shot.owner_immunity) << '\n';
                    return 1;
                }
            }
            mcr::simulation::FunProjectileMotion missile{
                {5.482646465F, -2.340971947F, 0.04F},
                {-4.371138829e-8F, 1.0F, 0.0F}, 1.083333373F};
            bool contacted = false;
            for (int tick = 505; tick <= 570; ++tick) {
                missile.speed = std::min(7.5F,
                    missile.speed + 10.0F / mcr::simulation::fun_projectile_manager_rate);
                const auto previous = missile.position;
                mcr::simulation::advance_fun_projectile(missile);
                const auto contact = mcr::simulation::find_fun_projectile_edge_contact(
                    world, previous, missile.position, 0);
                if (!contact) continue;
                if (tick != 570 ||
                    std::abs(contact->position.x - 5.482646465F) > 0.00002F ||
                    std::abs(contact->position.y + 0.225300953F) > 0.00002F) {
                    std::cerr << "FAIL: original world 41 ID-3 edge contact at tick " << tick
                              << " xyz=" << contact->position.x << ',' << contact->position.y
                              << ',' << contact->position.z << std::endl;
                    return 1;
                }
                contacted = true;
                break;
            }
            if (!contacted) {
                std::cerr << "FAIL: original world 41 ID-3 edge contact missing\n";
                return 1;
            }
        }
        // Original ID-8 two-shot edge hook, run 20261205T001501Z-3665569.
        if (resource == 41) {
            using namespace mcr::simulation;
            constexpr std::array<float, 2> xs{5.452646255F, 5.512646675F};
            constexpr std::array<int, 2> ticks{571, 569};
            constexpr std::array<float, 2> ys{-0.175345853F, -0.275256068F};
            for (std::size_t slot = 0; slot < xs.size(); ++slot) {
                FunProjectileMotion shot{{xs[slot], -2.340971947F, 0.04F},
                                         {-4.371138829e-8F, 1.0F, 0.0F}, 1.083333373F};
                bool contacted = false;
                for (int tick = 505; tick <= ticks[slot]; ++tick) {
                    shot.speed = std::min(7.5F, shot.speed + 10.0F / fun_projectile_manager_rate);
                    const auto previous = shot.position;
                    advance_fun_projectile(shot);
                    const auto contact = find_fun_projectile_edge_contact(
                        world, previous, shot.position, 0);
                    if (!contact) continue;
                    if (tick != ticks[slot] ||
                        std::abs(contact->position.x - xs[slot]) > 0.00002F ||
                        std::abs(contact->position.y - ys[slot]) > 0.00002F) {
                        std::cerr << "FAIL: original ID-8 slot " << slot << " edge tick "
                                  << tick << " xy=" << contact->position.x << ','
                                  << contact->position.y << std::endl;
                        return 1;
                    }
                    contacted = true;
                    break;
                }
                if (!contacted) {
                    std::cerr << "FAIL: original ID-8 edge contact missing for slot "
                              << slot << std::endl;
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
        // Original ID-2 run 20261204T225503Z-3559305: one sampled bounce.
        if (resource == 41) {
            using namespace mcr::simulation;
            // Ordered vertex triples from the original tick-560 candidate list.
            constexpr std::array<std::array<std::int16_t, 3>, 9> original_faces{{
                {73,72,74}, {73,74,75}, {75,74,76}, {75,76,77},
                {77,76,78}, {77,78,79}, {79,78,80}, {79,80,81}, {81,80,82}
            }};
            std::vector<std::uint32_t> native_candidates;
            world.collect_faces(5.482646465F, -0.249999613F,
                                5.482646465F, -0.212499619F, native_candidates);
            if (native_candidates.size() != original_faces.size()) {
                std::cerr << "FAIL: Plasma candidate count original="
                          << original_faces.size() << " native=" << native_candidates.size()
                          << std::endl;
                return 1;
            }
            for (std::size_t i = 0; i < original_faces.size(); ++i) {
                if (native_candidates[i] >= world.faces().size() ||
                    world.faces()[native_candidates[i]].vertices != original_faces[i]) {
                    std::cerr << "FAIL: Plasma candidate order at " << i << std::endl;
                    return 1;
                }
            }
            for (const auto& triple : original_faces) {
                const auto found = std::find_if(world.faces().begin(), world.faces().end(),
                    [&](const auto& face) { return face.vertices == triple; });
                if (found == world.faces().end()) {
                    std::cerr << "FAIL: original Plasma candidate face missing from world 41" << std::endl;
                    return 1;
                }
            }
            const auto native_contact = find_fun_projectile_edge_contact(
                world, {5.482646465F, -0.249999613F, 0.04F},
                {5.482646465F, -0.212499619F, 0.04F}, 0);
            if (!native_contact || native_contact->face_index != 89U ||
                native_contact->edge_index != 1U) {
                std::cerr << "FAIL: native Plasma face 89 edge 1 not found" << std::endl;
                return 1;
            }
            const auto& native_face = world.faces()[native_contact->face_index];
            if (std::find(original_faces.begin(), original_faces.end(), native_face.vertices) ==
                original_faces.end()) {
                std::cerr << "FAIL: native Plasma edge face absent from original candidates" << std::endl;
                return 1;
            }
            OriginalVehicleState car{};
            car.pos_x = 5.482646469201176;
            car.pos_y = -2.4392135366797447;
            car.yaw = 1.570796327;
            car.forward_x = -2.0510342851735343e-10;
            car.forward_y = 1.0;
            car.current_health = 60;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{};
            equipment.front[0] = {1U, 1U, 1U};
            FunFrontProjectileWorld plasma(world);
            plasma.reset({2, -1, -1});
            for (int tick = 504; tick <= 561; ++tick) {
                plasma.update(car, params, 0.0892138705F, equipment,
                              {true, false, false}, {tick == 504, false, false});
                if (plasma.shots().size() != 1U) {
                    std::cerr << "FAIL: Plasma missing at tick " << tick << std::endl;
                    return 1;
                }
                const auto& shot = plasma.shots()[0];
                if (tick == 504 || tick == 559 || tick == 560 || tick == 561) {
                    const float expected_x = tick <= 559 ? 5.482646465F :
                                             tick == 560 ? 5.449543953F : 5.416441441F;
                    const float expected_y = tick == 504 ? -2.312499762F :
                                             tick == 559 ? -0.249999613F :
                                             tick == 560 ? -0.232379004F : -0.214758396F;
                    const float expected_dx = tick <= 559 ? 0.0F : -0.882728636F;
                    const float expected_dy = tick <= 559 ? 1.0F : 0.469883054F;
                    if (std::abs(shot.motion.position.x - expected_x) > 0.00002F ||
                        std::abs(shot.motion.position.y - expected_y) > 0.00002F ||
                        std::abs(shot.motion.direction.x - expected_dx) > 0.00002F ||
                        std::abs(shot.motion.direction.y - expected_dy) > 0.00002F ||
                        shot.lifetime != 480 - (tick - 503)) {
                        std::cerr << "FAIL: original Plasma sample tick " << tick
                                  << " position=" << shot.motion.position.x << ','
                                  << shot.motion.position.y << " direction="
                                  << shot.motion.direction.x << ',' << shot.motion.direction.y
                                  << " lifetime=" << shot.lifetime << std::endl;
                        return 1;
                    }
                }
            }
        }
        // Prepared original ID-7 launch, run 20261205T175159Z-394903.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState car{};
            car.pos_x = 5.482646469201176;
            car.pos_y = -2.4392135366797447;
            car.yaw = 1.5707963705062866;
            car.forward_x = std::cos(car.yaw);
            car.forward_y = std::sin(car.yaw);
            car.current_health = 60;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F;
            params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{};
            equipment.front[0] = {1U, 1U, 1U};
            FunFrontProjectileWorld quantum(world);
            quantum.reset({7, -1, -1});
            for (int tick = 504; tick <= 593; ++tick) {
                quantum.update(car, params, 0.0892138705F, equipment,
                               {true, false, false}, {tick == 504, false, false});
                if (quantum.shots().size() != 1U) {
                    std::cerr << "FAIL: Quantumtorpedo missing at tick " << tick << std::endl;
                    return 1;
                }
                if (tick != 504 && tick != 510 && tick != 591 && tick != 592 && tick != 593)
                    continue;
                const auto& shot = quantum.shots()[0];
                const float ex = tick < 592 ? 5.482646465F : tick == 592 ? 5.448011398F : 5.413070202F;
                const float ey = tick == 504 ? -2.341319084F : tick == 510 ? -2.281944036F :
                                 tick == 591 ? -0.256943524F : tick == 592 ? -0.238507137F : -0.219907597F;
                const float dx = tick < 592 ? 0.0F : -0.882728636F;
                const float dy = tick < 592 ? 1.0F : 0.469883054F;
                const float speed = tick == 504 ? 1.041666627F : tick == 510 ? 1.291666389F :
                                    tick == 591 ? 4.666666985F : tick == 592 ? 4.708333492F : 4.75F;
                if (std::abs(shot.motion.position.x - ex) > 0.00002F ||
                    std::abs(shot.motion.position.y - ey) > 0.00002F ||
                    std::abs(shot.motion.direction.x - dx) > 0.00002F ||
                    std::abs(shot.motion.direction.y - dy) > 0.00002F ||
                    std::abs(shot.motion.speed - speed) > 0.00002F ||
                    shot.lifetime != 720 - (tick - 503)) {
                    std::cerr << "FAIL: original Quantumtorpedo sample tick " << tick
                              << " pos=" << shot.motion.position.x << ',' << shot.motion.position.y
                              << " dir=" << shot.motion.direction.x << ',' << shot.motion.direction.y
                              << " life=" << shot.lifetime << std::endl;
                    return 1;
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
            const auto requests = lasers.cue_requests();
            const auto shield_request = std::find_if(requests.begin(), requests.end(), [](const auto& cue) {
                return cue.kind == mcr::simulation::FunProjectileCueKind::shield;
            });
            const auto shield_count = std::count_if(requests.begin(), requests.end(), [](const auto& cue) {
                return cue.kind == mcr::simulation::FunProjectileCueKind::shield;
            });
            if (car.current_health != (shield ? 40 : 20) ||
                equipment.special_remaining != 0U || !lasers.shots().empty() ||
                car.fun_shield_block_position.has_value() || shield_count != (shield ? 1 : 0) ||
                (shield && (std::abs(shield_request->position[0] - 5.482646255F) > 0.00001F ||
                            std::abs(shield_request->position[1] - (-1.490000429F)) > 0.00001F))) {
                std::cerr << "FAIL: original prepared Laser self-hit" << std::endl;
                return 1;
            }
        }
        // Native integration fixture: reuse the observed self-hit geometry with
        // prepared health 30 and score 1. This is not an original score trace.
        if (resource == 41) {
            using namespace mcr::simulation;
            OriginalVehicleState car{};
            car.pos_x = 5.482646469201176; car.pos_y = -2.4392135366797447;
            car.yaw = 1.570796327; car.forward_x = -2.0510342851735343e-10;
            car.forward_y = 1.0; car.current_health = 30;
            OriginalVehicleParameters params{};
            params.bounding_radius = 0.0452568382F; params.aspect_scale = 0.5072847605F;
            FunRefillState equipment{}; equipment.front[0] = {1U, 1U, 1U};
            FunFrontProjectileWorld lasers(world); lasers.reset({4, -1, -1});
            FunVehicleLifecycle lifecycle(car, world);
            FunModeSession match({FunMode::deathmatch, FunLimitKind::score, 10, 2});
            match.credited_elimination(0, 1);
            for (int tick = 504; tick <= 520; ++tick) {
                if (tick == 520) {
                    car.pos_x = 5.482646255493164; car.pos_y = -1.4900004291534423;
                }
                lasers.update(car, params, 0.0892138705F, equipment,
                              {true, false, false}, {tick == 504, false, false});
            }
            if (car.current_health != -10 || !car.fun_self_damage_penalty) {
                std::cerr << "FAIL: lethal self-hit did not set penalty latch" << std::endl;
                return 1;
            }
            lifecycle.post_step(car);
            if (!car.car_active && car.fun_self_damage_penalty)
                match.flagged_destruction_penalty(0U);
            if (car.car_active || match.score(0) != 0) {
                std::cerr << "FAIL: lethal self-hit penalty integration" << std::endl;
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
        std::cout << "course=" << resource << " candidates=" << candidates.size()
                  << " fnv1a64=0x" << std::hex
                  << objective_candidate_record_fnv1a64(candidates) << std::dec << '\n';
    }
}

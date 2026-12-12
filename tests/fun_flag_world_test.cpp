#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/original_object_contact.hpp"

#include <array>
#include <iostream>

using namespace mcr::simulation;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };
    const auto course = CourseCollisionWorld::from_triangles(
        {{0,0,0}, {2,0,0}, {0,2,0}}, {{{0,1,2}, {-1,-1,-1}, 0,0,7,0,0}});
    FunRefillWorld refill_world(course);
    std::uint32_t refill_rng = 1U;
    refill_world.initialize(1U, {}, refill_rng);
    check(refill_world.objects().size() == 1U, "refill object initialized");
    OriginalVehicleState pickup_car;
    OriginalVehicleParameters pickup_params;
    FunRefillState equipment{};
    equipment.front[0] = {3U, 4U, 0U};
    const auto pos = refill_world.objects()[0].placement.position;
    pickup_car.pos_x = pos.x; pickup_car.pos_y = pos.y; pickup_car.pos_z = pos.z;
    const auto rng_before_contact = refill_rng;
    const auto collected = refill_world.collect(pickup_car, pickup_params, equipment);
    check(collected.ammo == 1U && collected.armor == 0U &&
          equipment.front[0].remaining == 12U && refill_world.objects().empty() &&
          refill_rng == rng_before_contact,
          "contact refills and defers replacement and RNG consumption");
    pickup_car.car_active = false;
    const auto spawned = refill_world.replace(pickup_car, collected, refill_rng);
    check(refill_world.objects().size() == 1U && spawned.size() == 1U &&
          spawned[0].position.x == refill_world.objects()[0].placement.position.x &&
          spawned[0].position.y == refill_world.objects()[0].placement.position.y &&
          refill_rng != rng_before_contact,
          "replacement reports its actual position after vehicle lifecycle processing");
    check(refill_world.replace(pickup_car, {}, refill_rng).empty(),
          "no collection produces no replacement events");
    pickup_car.car_active = false;
    check(refill_world.update(pickup_car, pickup_params, equipment, refill_rng) == 0U,
          "inactive vehicle cannot collect refill");
    refill_world.reset();
    check(refill_world.objects().empty(), "refill objects reset");
    const FunObjectiveCandidate candidate{0, 0, 0, {0.0F, 0.0F, 0.0F}, 0};
    {
        // r208 fills an Original allocator clone with flag slot 0, pickup
        // slot 1 and mines in the rest, then creates a mine and another flag.
        FunObjectClock clock;
        OriginalVehicleState collector{}; collector.pos_x = 5.0;
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&collector, &params, 0.0F}}};
        FunFlagWorld flag({candidate}, std::nullopt, 1U);
        flag.use_shared_object_clock(&clock);
        FunModeSession session({FunMode::capture_flag, FunLimitKind::score, 10, 1});
        flag.update(session, vehicles);
        check(flag.ground_flag().has_value() && clock.pool.at(0U).kind == 11U,
              "ground flag owns protected pool slot zero");
        FunRefillWorld pickups(course, &clock);
        pickups.probe_set_objects({{{{0.0F, 0.0F, 0.0F}, 0U, 0}, 9U}});
        FunRearMineWorld rear(course.world_half_extent(), nullptr, &clock);
        OriginalVehicleState owner{}; owner.car_active = true;
        FunRefillState equipment{}; equipment.rear_remaining = 700U;
        for (std::size_t i = 2U; i < 600U; ++i) {
            const auto result = rear.deploy(owner, equipment, 0U, 0, true);
            check(result.mine_created && rear.mines().back().slot == i, "flag pool fills in slot order");
        }
        const auto replacement = rear.deploy(owner, equipment, 0U, 0, true);
        check(replacement.object_evicted && rear.mines().back().slot == 1U &&
                  pickups.objects().empty() && flag.ground_flag().has_value() &&
                  clock.pool.at(0U).kind == 11U,
              "mine evicts pickup and preserves the protected flag");
        FunFlagWorld second({candidate}, std::nullopt, 1U);
        second.use_shared_object_clock(&clock);
        FunModeSession second_session({FunMode::capture_flag, FunLimitKind::score, 10, 1});
        second.update(second_session, vehicles);
        check(second.ground_flag().has_value() && second.allocation_evicted() &&
                  clock.pool.at(0U).kind == 11U && clock.pool.at(1U).kind == 11U,
              "second flag replaces first eligible mine, matching the prepared clone");
        rear.reset();
        check(clock.pool.at(0U).kind == 11U && clock.pool.at(1U).kind == 11U &&
                  clock.pool.active_count() == 2U,
              "rear reset cannot release either protected flag slot");
        collector.pos_x = 0.0;
        flag.stage_update(session, vehicles);
        flag.update(session, vehicles);
        check(session.carrier() == 0U && !flag.ground_flag() && !clock.pool.is_active(0U),
              "flag collection releases its shared slot");
        const auto after_contact = rear.deploy(owner, equipment, 0U, 0, true);
        check(after_contact.mine_created && rear.mines().back().slot == 0U,
              "collected flag slot is reusable");
        flag.reset();
        check(clock.pool.at(0U).kind == 0U && clock.pool.at(1U).kind == 11U,
              "reset cannot release a slot reassigned after collection");
        flag.use_shared_object_clock(nullptr);
        second.use_shared_object_clock(nullptr);
    }
    {
        FunObjectClock clock;
        for (std::size_t i = 0; i < 600U; ++i)
            check(clock.allocate({11U, 0.0F, 0.0F, 0.0F, 100}).has_value(), "protected pool fixture fills");
        FunFlagWorld flag({candidate}, std::nullopt, 1U);
        flag.use_shared_object_clock(&clock);
        OriginalVehicleState far{}; far.pos_x = 5.0;
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&far, &params, 0.0F}}};
        FunModeSession session({FunMode::capture_flag, FunLimitKind::score, 10, 1});
        flag.update(session, vehicles);
        check(flag.placement_failed() && !flag.ground_flag() && clock.pool.active_count() == 600U,
              "full protected pool refuses flag allocation without replacing another flag");
        flag.use_shared_object_clock(nullptr);
    }
    {
        // Original prepared Keep run 20261204T020742Z-2589387, lifecycle
        // rows 740..742: the established carrier is destroyed at 741, while
        // loss, replacement and a second counter decrement occur at 742.
        OriginalVehicleState carrier{};
        OriginalVehicleParameters carrier_params{};
        const std::array<FunFlagVehicle, 1> carrier_vehicles{{{&carrier, &carrier_params, 0.0F}}};
        FunFlagWorld loss_world({candidate}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        keep.flag_acquired(0U);
        for (int i = 0; i < 241; ++i) keep.tick();
        check(keep.score(0) == 2 && keep.keep_counter() == 240,
              "prepared Keep carrier reaches original tick-740 score and counter");
        loss_world.stage_update(keep, carrier_vehicles);
        carrier.car_active = false;
        loss_world.update(keep, carrier_vehicles);
        keep.tick();
        check(keep.carrier() == 0U && !loss_world.ground_flag() &&
              keep.score(0) == 2 && keep.keep_counter() == 239,
              "original tick 741 retains destroyed carrier and decrements counter");
        loss_world.update(keep, carrier_vehicles);
        keep.tick();
        check(!keep.carrier() && loss_world.ground_flag() &&
              keep.score(0) == 2 && keep.keep_counter() == 238,
              "original tick 742 replaces flag and retains the Keep score");
    }
    {
        // Static ordering: 0x4208b6 tests the staged swept probes before the
        // carrier-loss check at 0x4209b9, with no active-field guard in
        // FUN_0040edc0. This prepared boundary lacks original runtime proof.
        OriginalVehicleState crossing{};
        crossing.pos_x = 0.25;
        OriginalVehicleParameters crossing_params{};
        const std::array<FunFlagVehicle, 1> crossing_vehicles{{{&crossing, &crossing_params, 0.0F}}};
        FunFlagWorld crossing_world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1U);
        FunModeSession ctf({FunMode::capture_flag, FunLimitKind::score, 10, 1});
        ctf.flag_acquired(0U);
        crossing_world.update(ctf, crossing_vehicles);
        crossing.pos_x = 0.75;
        crossing_world.stage_update(ctf, crossing_vehicles);
        crossing.car_active = false;
        crossing_world.update(ctf, crossing_vehicles);
        check(!ctf.carrier() && ctf.score(0) == 1 && crossing_world.ground_flag(),
              "staged CTF crossing scores before loss after same-update destruction");
    }
    {
        // Prepared original Keep run 20261205T213428Z-635142: contact and
        // fatal health at tick 500, carrier 0/score 1/active 0 afterward;
        // tick 501 clears the carrier and retains the point.
        OriginalVehicleState dying{};
        dying.pos_x = 4.0;
        OriginalVehicleParameters dying_params{};
        const std::array<FunFlagVehicle, 1> dying_vehicles{{{&dying, &dying_params, 0.1F}}};
        FunFlagWorld fatal_world({candidate}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        FunVehicleLifecycle lifecycle(dying, course);
        fatal_world.update(keep, dying_vehicles);
        check(fatal_world.ground_flag().has_value(), "fatal-contact fixture starts with flag");
        dying.pos_x = dying.pos_y = dying.pos_z = 0.0;
        dying.current_health = -1;
        fatal_world.stage_update(keep, dying_vehicles);
        check(!fatal_world.ground_flag() && !keep.carrier(),
              "flag contact is staged before destruction and carrier publication");
        lifecycle.post_step(dying);
        fatal_world.update(keep, dying_vehicles);
        keep.tick();
        check(!dying.car_active && keep.carrier() == 0U && keep.score(0) == 1 &&
              keep.keep_counter() == 239,
              "fatal flag contact matches original pickup and point at tick 500");
        check(fatal_world.flag_collected_by() == std::optional<std::size_t>(0U),
              "fatal contact still records the pickup of the dying car");
        fatal_world.update(keep, dying_vehicles);
        keep.tick();
        check(!fatal_world.flag_collected_by(), "no pickup is recorded at the loss update");
        check(!keep.carrier() && keep.score(0) == 1 && keep.keep_counter() == 238 &&
              fatal_world.ground_flag(),
              "fatal flag contact matches original loss and retained point at tick 501");
    }
    {
        // Pinned 0x420934..0x4209d4 decrements the Keep counter before loss.
        // This boundary is instruction-supported; no original runtime sample
        // at counter zero and destruction has yet been captured.
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        keep.flag_acquired(0U);
        for (int i = 0; i < 240; ++i) keep.tick();
        check(keep.score(0) == 1, "Keep counter reaches zero without awarding");
        keep.flag_lost_after_carrier_update();
        keep.tick();
        check(keep.score(0) == 2 && !keep.carrier(),
              "Keep loss after zero counter awards before clearing carrier");
    }
    OriginalVehicleState car;
    OriginalVehicleParameters params;
    const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
    FunFlagWorld world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1);
    FunModeSession capture({FunMode::capture_flag, FunLimitKind::score, 2, 1});
    world.update(capture, vehicles);
    check(capture.carrier() == 0 && !world.ground_flag() && capture.score(0) == 0,
          "contact picks up without capture score");
    check(world.flag_collected_by() == std::optional<std::size_t>(0U),
          "the pickup update records the collecting participant (kind 23 cue source)");
    world.update(capture, vehicles);
    check(!world.flag_collected_by() && capture.carrier() == 0U,
          "a carried flag is not collected again; the record clears each update");

    // Replay the contact window from the natural world-41 CTF run documented
    // in MCR-12-FUN-NATURAL-PICKUP.md. These observed x86 vehicle dimensions
    // make the native ellipse reject tick 730 and accept tick 731, matching
    // the original carrier transition. This checks sampled contact state, not
    // a second native-versus-original full driving simulation.
    const FunObjectiveCandidate observed_flag{
        0, 0, 0, {2.34375F, -5.15625F, 0.0F}, 0};
    OriginalVehicleState observed_car;
    observed_car.pos_x = 5.482646469201176;
    observed_car.pos_y = -2.439213536679745;
    observed_car.yaw = 1.570796327;
    observed_car.forward_x = -2.0510342851735343e-10;
    observed_car.forward_y = 1.0;
    OriginalVehicleParameters observed_params;
    observed_params.bounding_radius = 0.0452568382F;
    observed_params.aspect_scale = 0.5072847605F;
    const std::array<FunFlagVehicle, 1> observed_vehicles{{
        FunFlagVehicle{&observed_car, &observed_params, 0.0F}}};
    FunFlagWorld observed_world({observed_flag}, std::nullopt, 1U);
    FunModeSession observed_capture({FunMode::capture_flag,
                                    FunLimitKind::score, 2U, 1U});
    observed_world.update(observed_capture, observed_vehicles);
    check(!observed_capture.carrier() && observed_world.ground_flag(),
          "captured original spawn remains uncollected at race start");
    observed_car.pos_x = 2.456235286;
    observed_car.pos_y = -4.998122947;
    observed_car.yaw = 3.926990818;
    observed_car.forward_x = -0.707106781;
    observed_car.forward_y = -0.707106782;
    observed_world.update(observed_capture, observed_vehicles);
    check(!observed_capture.carrier() && observed_world.ground_flag(),
          "native contact rejects the original tick-730 sample");
    observed_car.pos_x = 2.444466869;
    observed_car.pos_y = -5.009891363;
    observed_world.update(observed_capture, observed_vehicles);
    check(observed_capture.carrier() == 0 && observed_capture.score(0) == 0 &&
          !observed_world.ground_flag(),
          "native contact matches the original tick-731 CTF pickup");

    // Narrow replay of the naturally driven world-41 CTF run in
    // MCR-12-FUN-NATURAL-PICKUP.md. The original QA controller sent keyboard
    // input only; these captured poses are used here to compare the pickup
    // boundary and the final swept capture crossing, not to claim a full
    // native-versus-original vehicle simulation.
    const FunObjectiveCandidate natural_spawn{
        0, 0, 0, {3.28125F, -3.75F, 0.0F}, 0};
    const FunObjectiveCandidate natural_replacement{
        0, 0, 0, {-2.34375F, -0.9375F, 0.0F}, 0};
    OriginalVehicleState natural_car;
    OriginalVehicleParameters natural_params;
    natural_params.bounding_radius = 0.0452568382F;
    natural_params.aspect_scale = 0.5072847605F;
    const std::array<FunFlagVehicle, 1> natural_vehicles{{
        FunFlagVehicle{&natural_car, &natural_params, 0.0892138705F}}};
    FunFlagWorld natural_world(
        {natural_spawn, natural_replacement},
        FunCaptureLine{{3.0392499F, -2.25282526F},
                       {6.03924465F, -2.24717426F}},
        1U);
    FunModeSession natural_capture(
        {FunMode::capture_flag, FunLimitKind::score, 2U, 1U});
    const auto set_natural_pose = [&](double x, double y, double yaw,
                                      double forward_x, double forward_y) {
        natural_car.pos_x = x;
        natural_car.pos_y = y;
        natural_car.pos_z = 0.0;
        natural_car.yaw = yaw;
        natural_car.forward_x = forward_x;
        natural_car.forward_y = forward_y;
    };
    set_natural_pose(5.482646469201176, -2.4392135366797447,
                     1.570796327, -2.0510342851735343e-10, 1.0);
    natural_world.update(natural_capture, natural_vehicles);
    check(natural_world.ground_flag() &&
          natural_world.ground_flag()->position.x == natural_spawn.position.x &&
          natural_world.ground_flag()->position.y == natural_spawn.position.y,
          "natural-run fixture starts with its observed world-41 objective");
    set_natural_pose(3.3733758302812764, -3.578137922106006,
                     4.31968989925, -0.3826834318439899, -0.9238795327271334);
    natural_world.update(natural_capture, natural_vehicles);
    check(!natural_capture.carrier() && natural_world.ground_flag(),
          "native rejects the natural-run tick-614 pickup sample");
    set_natural_pose(3.3671804624113424, -3.59368111666142,
                     4.31968989925, -0.3826834318439899, -0.9238795327271334);
    natural_world.update(natural_capture, natural_vehicles);
    check(natural_capture.carrier() == 0 && natural_capture.score(0) == 0 &&
          !natural_world.ground_flag(),
          "native matches natural-run tick-615 pickup with no CTF point");

    // The source run supplies a dense trace; this focused test resumes at the
    // captured pre-crossing window so omitted poses are not treated as one
    // large, artificial swept segment.
    natural_world.reset_probe_history();
    set_natural_pose(5.372190062734324, -2.352727010043223,
                     1.374446786125, 0.19509032184011116, 0.9807852804382424);
    natural_world.update(natural_capture, natural_vehicles);
    set_natural_pose(5.375457826569625, -2.336313545715668,
                     1.374446786125, 0.19509032184011116, 0.9807852804382424);
    natural_world.update(natural_capture, natural_vehicles);
    check(natural_capture.carrier() == 0 && natural_capture.score(0) == 0,
          "native has not captured on the natural-run tick-921 sample");
    set_natural_pose(5.3787255347898135, -2.3199000561349155,
                     1.374446786125, 0.19509032184011116, 0.9807852804382424);
    natural_world.update(natural_capture, natural_vehicles);
    check(!natural_capture.carrier() && natural_capture.score(0) == 1 &&
          natural_world.ground_flag() &&
          natural_world.ground_flag()->position.x == natural_replacement.position.x &&
          natural_world.ground_flag()->position.y == natural_replacement.position.y,
          "native matches natural-run tick-922 capture, point and replacement");

    // Natural world-41 Keep traces observe thirteen periodic awards; a
    // prepared original score-14 probe also observes the next periodic award.
    // Replay the natural pickup, then hold the captured carrier pose to isolate
    // fourteen scoring intervals; this is not a full vehicle trajectory match.
    const FunObjectiveCandidate natural_keep_flag{
        0, 0, 0, {1.875F, -7.03125F, 0.0F}, 0};
    OriginalVehicleState natural_keep_car;
    const std::array<FunFlagVehicle, 1> natural_keep_vehicles{{
        FunFlagVehicle{&natural_keep_car, &natural_params, 0.0892138705F}}};
    FunFlagWorld natural_keep_world({natural_keep_flag}, std::nullopt, 1U);
    FunModeSession natural_keep_session(
        {FunMode::keep_flag, FunLimitKind::minutes, 1U, 1U});
    const auto set_natural_keep_pose = [&](double x, double y, double yaw,
                                           double forward_x, double forward_y) {
        natural_keep_car.pos_x = x;
        natural_keep_car.pos_y = y;
        natural_keep_car.pos_z = 0.0;
        natural_keep_car.yaw = yaw;
        natural_keep_car.forward_x = forward_x;
        natural_keep_car.forward_y = forward_y;
    };
    set_natural_keep_pose(5.482646469201176, -2.4392135366797447,
                          1.570796327, -2.0510342851735343e-10, 1.0);
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    set_natural_keep_pose(1.9558210702054184, -6.857277264343837,
                          4.123340358375, -0.5555702325719423,
                          -0.8314696126016621);
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    check(!natural_keep_session.carrier() && natural_keep_session.score(0) == 0 &&
          natural_keep_world.ground_flag(),
          "native rejects the natural Keep tick-828 contact sample");
    set_natural_keep_pose(1.94629037517275, -6.870939599786723,
                          4.123340358375, -0.5555702325719423,
                          -0.8314696126016621);
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    natural_keep_session.tick();
    check(natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 1 &&
          !natural_keep_world.ground_flag(),
          "native matches natural Keep pickup and immediate point at tick 829");
    for (int i = 0; i < 239; ++i) {
        natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
        natural_keep_session.tick();
    }
    check(natural_keep_session.ticks() == 240U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 1,
          "native maps original tick 1068 counter zero without a second point");
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    natural_keep_session.tick();
    check(natural_keep_session.ticks() == 241U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 2,
          "native matches natural Keep periodic point at original tick 1069");
    for (int i = 0; i < 240; ++i) {
        natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
        natural_keep_session.tick();
    }
    check(natural_keep_session.ticks() == 481U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 2,
          "native maps the second natural Keep counter-zero sample");
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    natural_keep_session.tick();
    check(natural_keep_session.ticks() == 482U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 3,
          "native matches the second natural Keep periodic award");
    for (int i = 0; i < 240; ++i) {
        natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
        natural_keep_session.tick();
    }
    check(natural_keep_session.ticks() == 722U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 3,
          "native maps the third natural Keep counter-zero sample");
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    natural_keep_session.tick();
    check(natural_keep_session.ticks() == 723U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 4,
          "native matches the third natural Keep periodic award");
    for (int i = 0; i < 240; ++i) {
        natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
        natural_keep_session.tick();
    }
    check(natural_keep_session.ticks() == 963U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 4,
          "native maps the fourth natural Keep counter-zero sample");
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    natural_keep_session.tick();
    check(natural_keep_session.ticks() == 964U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 5,
          "native matches the fourth natural Keep periodic award");
    for (std::uint32_t period = 5; period <= 14; ++period) {
        for (int i = 0; i < 240; ++i) {
            natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
            natural_keep_session.tick();
        }
        check(natural_keep_session.ticks() == period * 241U - 1U &&
              natural_keep_session.carrier() == 0 &&
              natural_keep_session.score(0) == static_cast<int>(period),
              "native maps a later natural Keep counter-zero sample");
        natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
        natural_keep_session.tick();
        check(natural_keep_session.ticks() == period * 241U &&
              natural_keep_session.carrier() == 0 &&
              natural_keep_session.score(0) == static_cast<int>(period + 1U),
              "native matches a later Keep periodic award boundary");
    }
    check(natural_keep_session.ticks() == 3'374U &&
          natural_keep_session.carrier() == 0 && natural_keep_session.score(0) == 15,
          "native continues through fourteen Keep periodic awards after pickup");
    natural_keep_car.car_active = false;
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    check(natural_keep_session.carrier() == 0 && !natural_keep_world.ground_flag() &&
          natural_keep_session.score(0) == 15,
          "inactive Keep carrier is retained on the request update");
    natural_keep_session.tick();
    natural_keep_world.update(natural_keep_session, natural_keep_vehicles);
    check(!natural_keep_session.carrier() && natural_keep_world.ground_flag() &&
          natural_keep_session.score(0) == 15,
          "native Keep carrier loss replaces the objective without changing score");

    car.pos_x = 1.0;
    world.update(capture, vehicles);
    check(!capture.carrier() && capture.score(0) == 1 && world.ground_flag(),
          "crossing target scores and places another flag");
    // Return around the end of the capture line. Going directly from x=1
    // to x=0 crosses it in the pickup tick and legitimately captures again.
    car.pos_y = 2.0;
    world.update(capture, vehicles);
    car.pos_x = 0.0;
    world.update(capture, vehicles);
    car.pos_y = 0.0;
    world.update(capture, vehicles);
    check(capture.carrier() == 0, "second flag can be picked up");
    car.car_active = false;
    world.update(capture, vehicles);
    check(capture.carrier() == 0 && !world.ground_flag() && capture.score(0) == 1,
          "inactive Capture carrier remains held on the request update");
    world.update(capture, vehicles);
    check(!capture.carrier() && world.ground_flag() && capture.score(0) == 1,
          "carrier destruction replaces flag without score");
    world.update(capture, vehicles);
    check(!capture.carrier(), "inactive vehicle cannot pick up");
    world.reset();
    capture.reset();
    car.car_active = true;
    car.pos_x = 0.0;
    world.update(capture, vehicles);
    check(capture.carrier() == 0 && capture.score(0) == 0, "world and session reset");

    FunFlagWorld same_tick_world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1);
    FunModeSession same_tick({FunMode::capture_flag, FunLimitKind::score, 2, 1});
    car.pos_x = 1.0;
    same_tick_world.update(same_tick, vehicles);
    car.pos_x = 0.0;
    same_tick_world.update(same_tick, vehicles);
    check(same_tick.score(0) == 1 && !same_tick.carrier(),
          "pickup followed by segment crossing is processed in same update");

    {
        // Original prepared CTF pickup, run 20261207T031041Z-2470061
        // (analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md): a teleport onto the
        // objective swept across the kind-2 capture segment. The original scored 1
        // and relocated the objective in the same post-update row, with no carrier
        // row. Native matches this: contact is staged before the probe crossing,
        // so the pickup is accepted and captured in one update. The QA objective
        // fixture calls reset_probe_history after its teleport, so it cannot show
        // this sweep; that is fixture behaviour, not a rule difference. This case
        // uses the synthetic world, not the original course geometry or coordinates.
        FunFlagWorld sweep_world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1U);
        FunModeSession sweep({FunMode::capture_flag, FunLimitKind::score, 10, 1});
        car.car_active = true;
        car.pos_x = 1.0; car.pos_y = 0.0; car.pos_z = 0.0;
        sweep_world.update(sweep, vehicles);
        check(!sweep.carrier() && sweep.score(0) == 0 && sweep_world.ground_flag().has_value(),
              "teleport fixture starts outside the objective with the flag placed");
        car.pos_x = 0.0;
        sweep_world.update(sweep, vehicles);
        check(!sweep.carrier() && sweep.score(0) == 1 && sweep_world.ground_flag().has_value(),
              "teleport onto objective across capture segment scores and relocates in one update");
    }

    FunFlagWorld rebased_world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1);
    FunModeSession rebased({FunMode::capture_flag, FunLimitKind::score, 2, 1});
    car.pos_x = 1.0;
    rebased_world.update(rebased, vehicles);
    car.pos_x = 0.0;
    rebased_world.reset_probe_history();
    rebased_world.update(rebased, vehicles);
    check(rebased.carrier() == 0 && rebased.score(0) == 0,
          "probe reset after reposition prevents teleport from capturing");
    car.pos_x = 1.0;
    rebased_world.update(rebased, vehicles);
    check(!rebased.carrier() && rebased.score(0) == 1,
          "rebased probes still capture a later physical segment crossing");

    std::uint32_t shared_rng = 123U;
    FunFlagWorld shared({candidate}, std::nullopt, 1U);
    FunModeSession shared_match({FunMode::keep_flag, FunLimitKind::score, 1, 1});
    shared.use_shared_rng(shared_rng);
    car.pos_x = 3.0; car.pos_y = car.pos_z = 0.0;
    shared.update(shared_match, vehicles);
    check(shared_rng != 123U, "flag consumes the supplied shared RNG");
    const auto after_shared_draw = shared_rng;
    shared.reset();
    check(shared_rng == after_shared_draw, "flag reset does not rewind caller-owned RNG");

    FunFlagWorld missing({}, std::nullopt, 1);
    FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 1, 1});
    missing.update(keep, vehicles);
    check(missing.placement_failed() && !keep.carrier() && keep.score(0) == 0,
          "empty candidates fail safely without fabricated objective");
    FunFlagWorld keep_world({candidate}, std::nullopt, 1);
    car.pos_x = car.pos_y = car.pos_z = 0.0;
    car.car_active = true;
    keep_world.update(keep, vehicles);
    check(keep.carrier() == 0 && keep.score(0) == 1, "keep pickup uses same contact");

    // Captured CTF onset (run mcr13-pickup-flag-audio-a, world 41, model 0; MCR-13 round 211).
    // FUN_0040cf60 tests the flag with its definition radius 0.05 (dispatch row +0x10, static)
    // and the car extent +0x7e0 (0.0452568382, aspect +0x7e4). The probe half-length +0x80c
    // (0.0892138705) is not the contact extent: with it, tick 2534 would already touch the flag,
    // which the capture refutes. Flag position (-0.9375, 5.15625, 0) is the placed flag.
    const auto object_touch = [](double x, double y, double yaw, double fx, double fy,
                                 float extent, float object_x, float object_y,
                                 double radius) {
        OriginalVehicleState car;
        car.pos_x = x;
        car.pos_y = y;
        car.yaw = yaw;
        car.forward_x = fx;
        car.forward_y = fy;
        car.car_active = true;
        OriginalVehicleParameters params;
        params.bounding_radius = extent;
        params.aspect_scale = 0.5072847605F;
        return original_object_contact(car, params, object_x, object_y, 0.0F, radius);
    };
    constexpr float flag_x = -0.9375F, flag_y = 5.15625F;
    check(!object_touch(-0.8789589787398313, 5.412418466665926, 4.31968989925,
                        -0.3826834318439899, -0.9238795327271334, 0.0452568382F,
                        flag_x, flag_y, 0.05),
          "captured tick 2534 is outside the flag contact");
    check(object_touch(-0.8789589787398313, 5.412418466665926, 4.31968989925,
                       -0.3826834318439899, -0.9238795327271334, 0.0892138705F,
                       flag_x, flag_y, 0.05),
          "the probe half-length would touch at tick 2534 (refuted by the capture)");
    check(!object_touch(-0.913148845095545, 5.336315038864484, 4.3678303353925445,
                        -0.33778129595811657, -0.9412246257407715, 0.0452568382F,
                        flag_x, flag_y, 0.05),
          "captured tick 2539 is outside the flag contact (margin +0.0025)");
    check(object_touch(-0.9196221077591162, 5.321004401733947, 4.391905180721532,
                       -0.31502576355967177, -0.9490831198022889, 0.0452568382F,
                       flag_x, flag_y, 0.05),
          "captured tick 2540 is inside the flag contact (margin -0.0060)");

    // Captured course oil (run mcr13-c49-oil-a, world 49 type-0 record at (0.030587, -6.122852),
    // definition 6, radius 0 from the dispatch row). Telemetry: recovery 0 -> 180 at tick 539,
    // with the key 411 cue at the record position in the same tick. Full-health Armor Up
    // (same run, object (0.61275, -6.12273)): contact at tick 576 with health 60 unchanged.
    check(!object_touch(-0.06316318570523305, -6.122852, 0.0, 1.0, 0.0, 0.0452568382F,
                        0.030587F, -6.122852F, 0.0),
          "captured tick 538 is outside the course-oil contact");
    check(object_touch(-0.051965369026879864, -6.122852, 0.0, 1.0, 0.0, 0.0452568382F,
                       0.030587F, -6.122852F, 0.0),
          "captured tick 539 is inside the course-oil contact (oil recovery 180)");
    constexpr float armor_x = 0.6127499341964722F, armor_y = -6.122734069824219F;
    check(!object_touch(0.42247898913115417, -6.122852, 0.0, 1.0, 0.0, 0.0452568382F,
                        armor_x, armor_y, 0.05),
          "captured tick 575 is outside the Armor Up contact");
    check(object_touch(0.4355908480602027, -6.122852, 0.0, 1.0, 0.0, 0.0452568382F,
                       armor_x, armor_y, 0.05),
          "captured tick 576 is inside the Armor Up contact (health 60 at full)");
    return failures == 0 ? 0 : 1;
}

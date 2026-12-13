// Native rule-ordering and two-participant flag contracts (MCR-12 audit).
//
// Evidence level: these fixtures encode the ordering recovered from static x86
// (analysis/evidence/FUN-MODE-RULE-STATIC.md: FUN_004201b0 contact/destruction/
// Keep/loss ordering, 0x420893..0x4208ca capture by the carrier only, the
// 7200-tick minute limit and finish mapping). They are NATIVE-ONLY regression
// checks. No original runtime trace covers these sequences, so they are not
// evidence of original fidelity.
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <vector>

using namespace mcr::simulation;

namespace {

int failures = 0;

void check(bool ok, const char* label) {
    if (!ok) {
        std::cerr << "FAIL: " << label << '\n';
        ++failures;
    }
}

FunObjectiveCandidate candidate_at(std::uint32_t face, float x, float y) {
    return FunObjectiveCandidate{face, 0, 0, {x, y, 0.0F}, 0};
}

// Capture line used by every fixture: x = 0.5, y in [-1, 1].
constexpr FunCaptureLine kLine{{0.5F, -1.0F}, {0.5F, 1.0F}};

void place_car(OriginalVehicleState& car, double x, double y) {
    car.pos_x = x;
    car.pos_y = y;
    car.pos_z = 0.0;
    car.car_active = true;
}

} // namespace

int main() {
    const auto flag = candidate_at(0, 0.0F, 0.0F);

    // Capture: the final capture is processed in the update before the limit
    // check in tick(); the match then finishes and later crossings do not score.
    {
        OriginalVehicleState car{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        FunFlagWorld world({flag}, kLine, 1U);
        FunModeSession ctf({FunMode::capture_flag, FunLimitKind::score, 1, 1});
        place_car(car, 0.0, 0.0);
        world.update(ctf, vehicles);
        ctf.tick();
        place_car(car, 0.25, 0.0);
        world.update(ctf, vehicles);
        ctf.tick();
        place_car(car, 0.75, 0.0);
        world.update(ctf, vehicles);
        check(ctf.score(0) == 1 && !ctf.carrier() && !ctf.finished(),
              "final capture is credited before the tick that checks the limit");
        ctf.tick();
        check(ctf.finished() && ctf.score(0) == 1,
              "score limit reached on capture finishes the match after the capture");
        place_car(car, 0.0, 0.0);
        world.update(ctf, vehicles);
        check(!ctf.carrier() && ctf.score(0) == 1,
              "finished session ignores later pickup");
    }

    // Capture time expiry while carrying (CTF, minute limit). Countdown ends at
    // tick 360; the remaining-time decrement runs for 7201 ticks, finishing at
    // ticks()==7560 (see MCR-12-FUN-TIME-LIMIT evidence). The carrier is retained
    // at expiry and a crossing after expiry scores nothing. Native-only.
    {
        OriginalVehicleState car{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        FunFlagWorld world({flag}, kLine, 1U);
        FunModeSession ctf({FunMode::capture_flag, FunLimitKind::minutes, 1, 1});
        for (int i = 0; i < 360; ++i) ctf.tick();
        check(ctf.green() && !ctf.finished(), "CTF time limit starts at green");
        place_car(car, 0.0, 0.0);
        world.update(ctf, vehicles);
        check(ctf.carrier() == 0U, "CTF pickup at green");
        while (!ctf.finished() && ctf.ticks() < 9000U) {
            world.update(ctf, vehicles);
            ctf.tick();
        }
        check(ctf.ticks() == 7560U && ctf.finished(),
              "CTF minute limit finishes at the mapped native tick 7560");
        check(ctf.carrier() == 0U && ctf.score(0) == 0,
              "CTF expiry retains the carrier without scoring");
        place_car(car, 0.25, 0.0);
        world.update(ctf, vehicles);
        place_car(car, 0.75, 0.0);
        world.update(ctf, vehicles);
        check(ctf.score(0) == 0, "crossing after CTF expiry does not score");
    }

    // Keep time expiry while carrying. Points: 1 at pickup, then one per 241
    // carrier updates starting at tick 601 (the counter sampled 239 at tick 361).
    // Awards at 601 + 241j for j = 0..28 are all <= 7560, giving 30 at finish.
    {
        OriginalVehicleState car{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        FunFlagWorld world({flag}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::minutes, 1, 1});
        for (int i = 0; i < 360; ++i) keep.tick();
        place_car(car, 0.0, 0.0);
        world.update(keep, vehicles);
        keep.tick();
        while (!keep.finished() && keep.ticks() < 9000U) {
            world.update(keep, vehicles);
            keep.tick();
        }
        check(keep.ticks() == 7560U && keep.score(0) == 30 && keep.carrier() == 0U,
              "Keep minute limit finishes while carrying with 30 points");
    }

    // Keep score limit while carrying. The Keep limit is value * 10 (= 10 for
    // value 1). Awards at 601 + 241j, the ninth periodic award is at tick 2529,
    // and it reaches the limit in that same tick.
    {
        OriginalVehicleState car{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        FunFlagWorld world({flag}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 1, 1});
        check(keep.score_limit() == 10, "Keep score limit is value times ten");
        for (int i = 0; i < 360; ++i) keep.tick();
        place_car(car, 0.0, 0.0);
        world.update(keep, vehicles);
        keep.tick();
        while (!keep.finished() && keep.ticks() < 9000U) {
            world.update(keep, vehicles);
            keep.tick();
        }
        check(keep.ticks() == 2529U && keep.score(0) == 10 && keep.carrier() == 0U,
              "Keep score limit finishes on the tick of the tenth point while carrying");
    }

    // Counter boundary at destruction. After 240 post-pickup ticks the counter
    // is zero. Destruction in update U requests loss; tick U decrements to -1
    // and awards. Update U+1 decrements again (no award) and clears the carrier.
    {
        OriginalVehicleState car{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        FunFlagWorld world({flag}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        place_car(car, 0.0, 0.0);
        world.update(keep, vehicles);
        keep.tick();
        for (int i = 0; i < 239; ++i) keep.tick();
        check(keep.keep_counter() == 0 && keep.score(0) == 1,
              "counter reaches zero without an award");
        car.car_active = false;
        world.update(keep, vehicles);
        check(keep.carrier() == 0U && !world.ground_flag(),
              "destruction request retains the carrier on its own update");
        keep.tick();
        check(keep.score(0) == 2 && keep.carrier() == 0U && keep.keep_counter() == 240,
              "boundary award happens on the destruction tick before loss");
        world.update(keep, vehicles);
        check(!keep.carrier() && world.ground_flag() && keep.score(0) == 2 &&
                  keep.keep_counter() == 239,
              "next update clears the carrier, replaces the flag and decrements once more");
        keep.tick();
        check(keep.score(0) == 2 && keep.keep_counter() == 239,
              "no carrier means no further Keep counter decrement");
    }

    // Pause/resume. Pausing means no session tick. Flag updates alone must not
    // change the Keep counter; the next tick then decrements exactly once.
    {
        OriginalVehicleState car{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        FunFlagWorld world({flag}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        place_car(car, 0.0, 0.0);
        world.update(keep, vehicles);
        keep.tick();
        const auto counter_before_pause = keep.keep_counter();
        for (int i = 0; i < 500; ++i) world.update(keep, vehicles);
        check(keep.keep_counter() == counter_before_pause && keep.score(0) == 1,
              "paused flag updates leave the Keep counter untouched");
        keep.tick();
        check(keep.keep_counter() == counter_before_pause - 1,
              "resumed tick decrements the Keep counter once");
    }

    // Restart and consecutive matches. Session and world reset clear the flag,
    // carrier and counter, but the caller-owned RNG continues its stream.
    {
        const std::array<FunObjectiveCandidate, 3> candidates{
            candidate_at(0, 50.0F, 50.0F), candidate_at(1, -50.0F, 50.0F),
            candidate_at(2, 0.0F, -50.0F)};
        OriginalVehicleState car{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        std::uint32_t rng = 77U;
        FunFlagWorld world(
            std::vector<FunObjectiveCandidate>(candidates.begin(), candidates.end()),
            std::nullopt, 1U);
        world.use_shared_rng(rng);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        // Car far from all candidates: each placement is exactly one RNG draw.
        place_car(car, 100.0, 100.0);
        std::uint32_t reference = 77U;
        (void)next_fun_objective_random(reference);
        world.update(keep, vehicles);
        check(rng == reference, "first placement consumes one RNG draw");
        const auto flag_pos = world.ground_flag();
        check(flag_pos.has_value(), "first placement sets a flag");
        if (flag_pos) {
            place_car(car, flag_pos->position.x, flag_pos->position.y);
            world.update(keep, vehicles);
            keep.tick();
        }
        check(keep.score(0) == 1 && keep.carrier() == 0U, "first match pickup");
        const auto rng_during_match = rng;
        keep.reset();
        world.reset();
        check(!keep.carrier() && keep.score(0) == 0 && keep.keep_counter() == 1 &&
                  !world.ground_flag(),
              "reset clears carrier, score and flag and restores the dormant clock");
        check(rng == rng_during_match, "reset does not rewind the shared RNG");
        place_car(car, 100.0, 100.0);
        (void)next_fun_objective_random(reference);
        world.update(keep, vehicles);
        check(rng == reference, "second match continues the RNG stream");
    }

    // Two participants (Section 8). Participant 1 is scripted; only the carrier
    // scores; non-carrier crossings do nothing. Native-only, from static ordering.
    {
        OriginalVehicleState car0{};
        OriginalVehicleState car1{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 2> vehicles{{
            {&car0, &params, 0.1F}, {&car1, &params, 0.1F}}};
        place_car(car0, -5.0, 5.0);
        place_car(car1, 0.0, 0.0);
        FunFlagWorld world({flag}, kLine, 1U);
        FunModeSession ctf({FunMode::capture_flag, FunLimitKind::score, 10, 2});
        world.update(ctf, vehicles);
        check(ctf.carrier() == 1U && ctf.score(0) == 0 && ctf.score(1) == 0 &&
                  !world.ground_flag(),
              "participant 1 picks up the flag");
        ctf.tick();
        place_car(car1, 0.25, 0.0);
        world.update(ctf, vehicles);
        ctf.tick();
        place_car(car1, 0.75, 0.0);
        world.update(ctf, vehicles);
        check(ctf.score(1) == 1 && ctf.score(0) == 0 && !ctf.carrier(),
              "participant 1 capture is credited to participant 1");
        ctf.tick();
    }
    {
        // Carrier loss through destruction of participant 1; participant 0 is
        // not credited and participant 1 can pick up again after respawn.
        OriginalVehicleState car0{};
        OriginalVehicleState car1{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 2> vehicles{{
            {&car0, &params, 0.1F}, {&car1, &params, 0.1F}}};
        place_car(car0, -5.0, 5.0);
        place_car(car1, 0.0, 0.0);
        FunFlagWorld world({flag}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 2});
        world.update(keep, vehicles);
        keep.tick();
        check(keep.carrier() == 1U && keep.score(1) == 1 && keep.score(0) == 0,
              "Keep pickup by participant 1 credits participant 1");
        car1.car_active = false;
        world.update(keep, vehicles);
        keep.tick();
        check(keep.carrier() == 1U && !world.ground_flag(),
              "destroyed participant 1 is retained on the request update");
        world.update(keep, vehicles);
        keep.tick();
        check(!keep.carrier() && world.ground_flag() && keep.score(1) == 1 &&
                  keep.score(0) == 0,
              "participant 1 loss replaces the flag without crediting participant 0");
        place_car(car1, 0.0, 0.0);
        world.update(keep, vehicles);
        check(keep.carrier() == 1U && keep.score(1) == 2,
              "respawned participant 1 can pick up the replacement and scores");
        for (int i = 0; i < 241; ++i) {
            world.update(keep, vehicles);
            keep.tick();
        }
        check(keep.score(1) == 3 && keep.score(0) == 0,
              "Keep periodic point is credited to the carrier participant");
    }
    {
        // Both participants cross the capture line in the same update. Only the
        // carrier (participant 1) is scored, matching the capture-by-carrier test
        // at 0x4208ca in FUN_004201b0. Runtime verification remains open.
        OriginalVehicleState car0{};
        OriginalVehicleState car1{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 2> vehicles{{
            {&car0, &params, 0.1F}, {&car1, &params, 0.1F}}};
        place_car(car0, 0.25, 0.5);
        place_car(car1, 0.0, 0.0);
        FunFlagWorld world({flag}, kLine, 1U);
        FunModeSession ctf({FunMode::capture_flag, FunLimitKind::score, 10, 2});
        world.update(ctf, vehicles);
        ctf.tick();
        place_car(car1, 0.25, -0.5);
        place_car(car0, 0.25, 0.5);
        world.update(ctf, vehicles);
        ctf.tick();
        place_car(car0, 0.75, 0.5);
        place_car(car1, 0.75, -0.5);
        world.update(ctf, vehicles);
        check(ctf.score(1) == 1 && ctf.score(0) == 0 && !ctf.carrier(),
              "simultaneous crossing scores only the carrier");
    }
    {
        // Both participants touch the flag in one update. The first active
        // contact in index order is taken, consistent with the object pass
        // consuming the object on acceptance (inferred, not runtime verified).
        OriginalVehicleState car0{};
        OriginalVehicleState car1{};
        OriginalVehicleParameters params{};
        const std::array<FunFlagVehicle, 2> vehicles{{
            {&car0, &params, 0.1F}, {&car1, &params, 0.1F}}};
        place_car(car0, 0.0, 0.0);
        place_car(car1, 0.0, 0.0);
        FunFlagWorld world({flag}, std::nullopt, 1U);
        FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 10, 2});
        world.update(keep, vehicles);
        check(keep.carrier() == 0U && keep.score(0) == 1 && keep.score(1) == 0,
              "simultaneous contact gives the flag to the first participant index");
    }

    if (failures == 0) std::cout << "fun_flag_rule_order: all checks passed\n";
    return failures == 0 ? 0 : 1;
}

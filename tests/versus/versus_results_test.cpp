#include "mcr/simulation/versus_results.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

using namespace mcr::simulation;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) {
            std::cerr << label << '\n';
            ++failures;
        }
    };
    const auto throws_invalid_argument = [&](auto&& fn, const char* label) {
        try {
            fn();
            check(false, label);
        } catch (const std::invalid_argument&) {
        }
    };

    {
        VersusResults results(std::array{false, true});
        std::array<VersusResultDriverState, 2> drivers{{{1, 3, false, 100}, {0, 3, false, 99}}};
        results.update(drivers);
        check(results.award({0, 0, false}, 0).extras == 0, "lead below one lap");
        drivers[1].route_remaining = 100;
        results.update(drivers);
        check(results.last_lap_passes().size() == 1U &&
                  results.last_lap_passes()[0].lapper == 0U &&
                  results.last_lap_passes()[0].lapped == 1U &&
                  results.last_lap_passes()[0].lead == 1,
              "last_lap_passes reports newly awarded pass once");
        results.update(drivers);
        check(results.last_lap_passes().empty(),
              "unchanged lead does not emit duplicate pass event");
        results.record_destruction(1, 0);
        results.record_destruction(1, 1);
        results.record_destruction(0, std::nullopt);
        check(results.lap_passes(0) == 1 && results.lap_passes(1) == 0,
              "whole-lap leads counted per driver");
        check(results.lap_leads(0)[1] == 1 && results.lap_leads(1)[0] == 0,
              "pair_max records maximum whole-lap lead per ordered pair");
        const auto& matrix = results.destructions();
        check(matrix[0][0] == 0 && matrix[1][0] == 0 &&
              matrix[0][1] == 1 && matrix[1][1] == 1,
              "retain attacker, victim and accident cells before folding");
        const auto first = results.award({0, 0, false}, 2);
        const auto second = results.award({1, 1, true}, 0);
        check(first.kills == 1 && first.accidents == 0 && first.extras == 850 &&
              first.credits() == 2450 && first.points == 1000, "pickup, kill and lap lead once");
        check(second.kills == 0 && second.accidents == 1 && second.credits() == 1400 &&
              second.points == 600, "diagonal source counts separately");
    }

    // Exhaustive Championship Lapping Bonus edge cases (FUN_004201b0 0x420a82..0x420b1d).
    {
        // Start of race: stationary car at (-1, 0) vs car crossing start line (0, 4000).
        VersusResults results(std::array{false, true, true});
        std::array<VersusResultDriverState, 3> drivers{{
            {0, 4, false, 4000, false},   // just crossed start line
            {-1, 4, false, 0, false},     // hasn't crossed start line yet
            {-1, 4, false, 0, true},      // retired/disconnected (car+0xb0a != 0)
        }};
        results.update(drivers);
        check(results.lap_passes(0) == 0 && results.last_lap_passes().empty(),
              "crossing start line ahead of stationary car gives gap < 1M -> no bonus");

        // Completing a full lap past stationary car (1, 4000) vs (-1, 0):
        // gap = 2M - 4000 = 1,996,000 -> lead = 1.
        // Driver 1 is active -> awards 1 pass & updates pair_max[0][1]=1.
        // Driver 2 is retired (car+0xb0a) -> skipped WITHOUT updating pair_max[0][2]!
        drivers[0] = {1, 4, false, 4000, false};
        results.update(drivers);
        check(results.lap_passes(0) == 1 && results.lap_leads(0)[1] == 1 &&
                  results.lap_leads(0)[2] == 0 &&
                  results.last_lap_passes().size() == 1U &&
                  results.last_lap_passes()[0].lapped == 1U,
              "retired opponent skipped without latching pair_max or awarding bonus");

        // If retired flag were cleared later, lead=1 still exceeds unlatched pair_max[0][2]=0.
        drivers[2].retired = false;
        results.update(drivers);
        check(results.lap_passes(0) == 2 && results.lap_leads(0)[2] == 1,
              "unlatched pair_max awards once opponent is no longer flagged retired");

        // Opponent 1 recovers a lap (lead drops 1 -> 0) and is lapped again (0 -> 1): no re-award.
        // Keep driver 2 retired so only pair (0, 1) is active for these assertions.
        drivers[2].retired = true;
        drivers[1] = {1, 4, false, 4000, false};
        results.update(drivers);
        check(results.lap_passes(0) == 2 && results.last_lap_passes().empty(),
              "recovering a lap emits no bonus and never decreases pair_max");
        drivers[0] = {2, 4, false, 4000, false};
        results.update(drivers);
        check(results.lap_passes(0) == 2 && results.last_lap_passes().empty(),
              "re-lapping to previously reached lead=1 does not re-award");

        // Multi-lap single-tick jump (lead 1 -> 3 in one update) awards ONE bonus, not two.
        drivers[0] = {4, 4, false, 4000, false};
        results.update(drivers);
        check(results.lap_passes(0) == 3 && results.lap_leads(0)[1] == 3 &&
                  results.last_lap_passes().size() == 1U &&
                  results.last_lap_passes()[0].lead == 3,
              "multi-lap single-tick jump sets pair_max directly and awards once");

        // Being lapped never awards the lapped driver.
        check(results.lap_passes(1) == 0 && results.lap_passes(2) == 0,
              "lapped drivers never earn lapping bonus");

        // CPU lapping another CPU on the same tick (ascending (i, j) order).
        VersusResults cpu_race(std::array{false, true, true});
        std::array<VersusResultDriverState, 3> cpu_drivers{{
            {0, 4, false, 1000, false},   // human (lapped by CPU 1)
            {2, 4, false, 1000, false},   // CPU 1 laps both human (0) and CPU 2 (2)
            {0, 4, false, 1000, false},   // CPU 2 (lapped by CPU 1)
        }};
        cpu_race.update(cpu_drivers);
        check(cpu_race.lap_passes(1) == 2 && cpu_race.last_lap_passes().size() == 2U &&
                  cpu_race.last_lap_passes()[0].lapper == 1U &&
                  cpu_race.last_lap_passes()[0].lapped == 0U &&
                  cpu_race.last_lap_passes()[1].lapper == 1U &&
                  cpu_race.last_lap_passes()[1].lapped == 2U,
              "CPU lapping human and CPU emits passes in ascending (i, j) order");
        const auto cpu_award = cpu_race.award({1, 0, true}, 0);
        check(cpu_award.extras == 1000 && cpu_award.breakdown.fields[6] == 1000 &&
                  cpu_award.credits() == 1000 + cpu_award.rank_credit,
              "each lapping bonus adds 500 credits to Extras and Total, 0 to Points");

        // Runout: lapping continues to trigger during the 600-tick post-finish runout.
        VersusResults runout(std::array{false, true});
        std::array<VersusResultDriverState, 2> rd{{
            {3, 3, false, 500, false},   // human finishes (key = 500)
            {2, 3, false, 100, false},   // CPU still running (key = 1,000,100 -> gap = 999,600 < 1M)
        }};
        runout.update(rd);
        check(!runout.race_finished() && runout.lap_passes(0) == 0,
              "finish with gap < 1M does not award during runout tick 0");
        rd[1] = {1, 3, false, 500, false}; // key = 2,000,500 -> lead = 2
        runout.update(rd);
        check(runout.lap_passes(0) == 1 && runout.last_lap_passes().size() == 1U,
              "lapping bonus still triggers during 600-tick post-finish runout");
        // Fresh race resets pair_max.
        VersusResults next_race(std::array{false, true});
        check(next_race.lap_passes(0) == 0 && next_race.lap_leads(0)[1] == 0,
              "next race starts with zeroed pair_max table");
    }
    {
        VersusResults results(std::array{false, true, true});
        std::array<VersusResultDriverState, 3> drivers{{
            {0, 1, false, 50}, {0, 1, false, 50}, {0, 1, false, 10}}};
        results.update(drivers);
        check(results.rank(0) == 2 && results.rank(1) == 1 && results.rank(2) == 0,
              "a later leader reverses tied drivers through the original swaps");
        check(results.finish_sound_rank(0) == 0 && results.finish_sound_rank(2) == 0,
              "rank copy reads row zero before its later exchange write");
        drivers[2].route_remaining = 50;
        results.update(drivers);
        check(results.rank(2) == 0, "tie preserves previous leader");
        check(results.finish_sound_rank(0) == 2, "next publication sees the exchanged rank");
        drivers[0] = {1, 1, false, 4189};
        results.update(drivers);
        check(results.rank(0) == 0 && !results.place(1) &&
              results.result_rows().at(1).participant == 1, "append unfinished CPUs by live rank");
    }
    {
        const std::array<bool, 4U> computers{false, true, true, true};
        VersusResults results(computers);
        std::array<VersusResultDriverState, 4U> drivers{};
        for (auto& driver : drivers) driver = {-1, 4, false};

        results.update(drivers);
        check(!results.place(0U) && !results.place(1U) && results.standings().empty(),
              "unfinished drivers have no synthesized place or order");
        check(!results.race_finished() &&
                  results.runout_remaining() == kVersusPostFinishTicks,
              "race-end runout remains untouched before the human finish");

        // A computer finishing first is assigned a place but does not satisfy
        // the participant-count gate for leaving the race.
        drivers[1] = {4, 4, false};
        results.update(drivers);
        check(results.place(1U) == 0U, "first CPU finisher receives place zero");
        check(results.runout_remaining() == kVersusPostFinishTicks &&
                  !results.race_finished(),
              "CPU completion does not start the human-only exit runout");

        // P0 and P2 finish during the same update. FUN_00421320 scans rows in
        // roster order, so P0 gets the earlier place even though P2 is a CPU.
        drivers[0] = {4, 4, false};
        drivers[2] = {3, 4, true}; // finish-lock is an alternate completion gate
        results.update(drivers);
        check(results.place(0U) == 1U && results.place(2U) == 2U,
              "same-update finishers are ordered by roster slot and finish-lock qualifies");
        check(!results.place(3U), "still-running CPU has no place");
        check(results.runout_remaining() == kVersusPostFinishTicks - 1U,
              "600-tick runout begins on the human's finishing update");

        const auto rows = results.standings();
        check(rows.size() == 3U && rows[0].participant == 1U && rows[0].place == 0U &&
                  rows[1].participant == 0U && rows[1].place == 1U &&
                  rows[2].participant == 2U && rows[2].place == 2U,
              "standings return only classified drivers in assigned place order");
        check(rows[0].computer_controlled && !rows[1].computer_controlled &&
                  rows[2].computer_controlled,
              "standings preserve CPU and human ownership");

        for (std::uint32_t i = 0; i < kVersusPostFinishTicks - 2U; ++i)
            results.update(drivers);
        check(!results.race_finished() && results.runout_remaining() == 1U,
              "race remains active until the final runout update");
        results.update(drivers);
        check(results.race_finished() && results.runout_remaining() == 0U,
              "race ends after exactly 600 qualifying updates including finish tick");
        results.update(drivers);
        check(results.race_finished() && results.runout_remaining() == 0U,
              "race-finished state stays latched");
    }

    {
        const std::array<bool, 1U> one_human{false};
        VersusResults results(one_human);
        std::array<VersusResultDriverState, 1U> drivers{{{1, 1, false}}};
        results.update(drivers);
        check(results.place(0U) == 0U && results.runout_remaining() == 599U,
              "single human can finish and starts the mode-zero runout");
    }

    {
        VersusResults results(std::array{false, true, false, true, false});
        results.update(std::array<VersusResultDriverState, 5>{{
            {2, 4, false, 10}, {0, 4, false, 30}, {4, 4, true, 0},
            {1, 4, false, 15}, {2, 4, false, 5}}});
        results.record_destruction(1, 0);
        results.record_destruction(4, 0);
        results.record_destruction(0, 0);
        results.record_destruction(2, 0);
        check(results.destructions()[0][2] == 0, "no awards for finished victims");
        const auto normal = results.result_rows();
        const auto cancel = results.result_rows(true);
        check(normal[0].participant == 2 && normal[1].participant == 4 &&
              normal[2].participant == 0, "ordinary order keeps unfinished rank");
        check(cancel[0].participant == 2 && cancel[1].participant == 3 &&
              cancel[2].participant == 1 && cancel[3].participant == 4 &&
              cancel[4].participant == 0, "Cancel respects finishers and groups by controller");
        const auto award = results.award(cancel[4], 2);
        check(award.points == 200 && award.rank_credit == 800 && award.accidents == 1 &&
              award.kills == 2 && award.breakdown.fields[0] == 1 && award.breakdown.fields[1] == 1 &&
              award.breakdown.fields[4] == 200 && award.breakdown.fields[5] == 300,
              "Cancel awards follow the cached order and exclude self kills");
    }

    throws_invalid_argument([] {
        const std::array<bool, 0U> no_drivers{};
        VersusResults invalid(no_drivers);
    }, "empty roster rejected");
    throws_invalid_argument([] {
        const std::array<bool, 2U> all_computers{true, true};
        VersusResults invalid(all_computers);
    }, "Versus roster without a human rejected");
    throws_invalid_argument([] {
        const std::array<bool, 9U> too_many{};
        VersusResults invalid(too_many);
    }, "roster above the eight-driver cap rejected");
    {
        const std::array<bool, 1U> one_human{false};
        VersusResults results(one_human);
        const std::array<VersusResultDriverState, 2U> wrong_size{};
        throws_invalid_argument([&] { results.update(wrong_size); },
                                "update with a different roster size rejected");
    }

    return failures == 0 ? 0 : 1;
}

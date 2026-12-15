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
        results.update(drivers);
        results.record_destruction(1, 0);
        results.record_destruction(1, 1);
        results.record_destruction(0, std::nullopt);
        check(results.lap_passes(0) == 1 && results.lap_passes(1) == 0,
              "whole-lap leads counted per driver");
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

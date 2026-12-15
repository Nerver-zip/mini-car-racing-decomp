#include "mcr/app/championship_ending.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition))                                                                          \
            throw std::runtime_error(#condition);                                                  \
    } while (false)

namespace {

using namespace mcr::app;
using namespace mcr::simulation;

std::array<std::uint8_t, 8> no_drivers() {
    std::array<std::uint8_t, 8> slots{};
    slots.fill(frontend_no_player);
    return slots;
}

void test_ordinary_race_has_no_resolution_steps() {
    ChampionshipTransition transition;
    ChampionshipProgress progress;
    const auto plan = plan_championship_resolution(transition, progress, no_drivers());
    CHECK(plan.done());
}

void test_promotion_failure_notices_follow_stable_driver_mapping() {
    ChampionshipTransition transition;
    transition.outcome = ChampionshipOutcome::promotion;
    transition.eliminated_humans[1] = true;
    transition.eliminated_humans[6] = true;
    std::array<std::uint8_t, 8> slots = no_drivers();
    slots[1] = 3;
    slots[6] = 0;
    const auto plan = plan_championship_resolution(transition, {}, slots);
    CHECK(plan.size == 2 && !plan.done());
    CHECK(plan.current()->action == ChampionshipResolutionAction::eliminated_human);
    CHECK(plan.current()->participant == 1 && plan.current()->driver_slot == 3);
    auto stepped = plan;
    stepped.acknowledge();
    CHECK(stepped.current()->participant == 6 && stepped.current()->driver_slot == 0);
    stepped.acknowledge();
    CHECK(stepped.done() && stepped.current() == nullptr);
    stepped.acknowledge();
    CHECK(stepped.cursor == stepped.size);
}

void test_missing_local_mapping_skips_failure_notice() {
    ChampionshipTransition transition;
    transition.outcome = ChampionshipOutcome::eliminated;
    transition.eliminated_humans[2] = true;
    const auto plan = plan_championship_resolution(transition, {}, no_drivers());
    CHECK(plan.done());
}

void test_single_player_winner_requests_dat359_once() {
    ChampionshipTransition transition;
    transition.outcome = ChampionshipOutcome::winner;
    transition.qualified[0] = true;
    ChampionshipProgress progress;
    progress.mode = ChampionshipMode::single;
    progress.human[0] = true;
    auto slots = no_drivers();
    slots[0] = 2;
    const auto plan = plan_championship_resolution(transition, progress, slots);
    CHECK(plan.size == 1);
    CHECK(plan.current()->action == ChampionshipResolutionAction::play_terminal_media);
    CHECK(plan.current()->participant == 0 && plan.current()->driver_slot == 2);
    CHECK(plan.current()->media_resource == 359U);
}

void test_local_winner_resolves_failures_before_each_survivor_media_call() {
    ChampionshipTransition transition;
    transition.outcome = ChampionshipOutcome::winner;
    transition.eliminated_humans[1] = true;
    transition.qualified[3] = true;
    transition.qualified[6] = true;
    ChampionshipProgress progress;
    progress.mode = ChampionshipMode::local;
    progress.human[1] = false;
    progress.human[3] = true;
    progress.human[6] = true;
    auto slots = no_drivers();
    slots[1] = 2;
    slots[3] = 0;
    slots[6] = 3;

    const auto plan = plan_championship_resolution(transition, progress, slots);
    CHECK(plan.size == 3);
    CHECK(plan.steps[0].action == ChampionshipResolutionAction::eliminated_human);
    CHECK(plan.steps[0].participant == 1 && plan.steps[0].driver_slot == 2);
    CHECK(plan.steps[1].action == ChampionshipResolutionAction::play_terminal_media);
    CHECK(plan.steps[1].participant == 3 && plan.steps[1].driver_slot == 0);
    CHECK(plan.steps[1].media_resource == championship_ending_resource_id);
    CHECK(plan.steps[2].action == ChampionshipResolutionAction::play_terminal_media);
    CHECK(plan.steps[2].participant == 6 && plan.steps[2].driver_slot == 3);

    auto aborted = plan;
    aborted.abort();
    CHECK(aborted.done() && aborted.current() == nullptr);
}

void test_cpus_never_receive_human_notices_or_terminal_media() {
    ChampionshipTransition transition;
    transition.outcome = ChampionshipOutcome::winner;
    transition.qualified[0] = true;
    transition.qualified[1] = true;
    ChampionshipProgress progress;
    progress.human[0] = false;
    progress.human[1] = false;
    progress.human[2] = false;
    auto slots = no_drivers();
    slots[0] = 0;
    slots[1] = 1;
    slots[2] = 2;
    CHECK(plan_championship_resolution(transition, progress, slots).done());
}

void test_every_terminal_human_mask_fits_and_preserves_original_call_order() {
    for (unsigned survivors = 0U; survivors < 256U; ++survivors) {
        ChampionshipTransition transition;
        transition.outcome = survivors == 0U ? ChampionshipOutcome::eliminated
                                              : ChampionshipOutcome::winner;
        ChampionshipProgress progress;
        auto slots = no_drivers();
        unsigned failed_count = 0U;
        unsigned winner_count = 0U;
        for (unsigned participant = 0U; participant < 8U; ++participant) {
            slots[participant] = static_cast<std::uint8_t>(participant);
            const bool survived = (survivors & (1U << participant)) != 0U;
            transition.qualified[participant] = survived;
            transition.eliminated_humans[participant] = !survived;
            progress.human[participant] = survived;
            failed_count += !survived;
            winner_count += survived;
        }

        const auto plan = plan_championship_resolution(transition, progress, slots);
        CHECK(plan.size == failed_count + winner_count);
        unsigned step = 0U;
        for (unsigned participant = 0U; participant < 8U; ++participant) {
            if (!transition.eliminated_humans[participant]) continue;
            CHECK(plan.steps[step].action == ChampionshipResolutionAction::eliminated_human);
            CHECK(plan.steps[step].participant == participant);
            ++step;
        }
        for (unsigned participant = 0U; participant < 8U; ++participant) {
            if (!transition.qualified[participant]) continue;
            CHECK(plan.steps[step].action == ChampionshipResolutionAction::play_terminal_media);
            CHECK(plan.steps[step].participant == participant);
            CHECK(plan.steps[step].media_resource == championship_ending_resource_id);
            ++step;
        }
        CHECK(step == plan.size && plan.done() == (plan.size == 0U));
    }
}

void test_movie_header() {
    // Exercise the same post-parse check as the frontend, including the zero
    // word at +4 that the first implementation mistook for the width.
    std::array<std::byte, 40> header{};
    header[6] = std::byte{0x40};
    header[7] = std::byte{1};
    header[8] = std::byte{168};
    header[10] = std::byte{20};
    header[20] = std::byte{0x1f};
    header[21] = std::byte{8};
    CHECK(mcr::app::valid_championship_movie(header));
    CHECK(!mcr::app::valid_championship_movie(std::span(header).first(23)));
    for (unsigned offset : {6U, 7U, 8U, 9U, 10U, 20U}) {
        auto corrupt = header;
        corrupt[offset] ^= std::byte{1};
        CHECK(!mcr::app::valid_championship_movie(corrupt));
    }
}

} // namespace

int main() try {
    test_movie_header();
    test_ordinary_race_has_no_resolution_steps();
    test_promotion_failure_notices_follow_stable_driver_mapping();
    test_missing_local_mapping_skips_failure_notice();
    test_single_player_winner_requests_dat359_once();
    test_local_winner_resolves_failures_before_each_survivor_media_call();
    test_cpus_never_receive_human_notices_or_terminal_media();
    test_every_terminal_human_mask_fits_and_preserves_original_call_order();
    std::cout << "mcr_championship_ending_test passed\n";
    return 0;
} catch (const std::exception &error) {
    std::cerr << "mcr_championship_ending_test: " << error.what() << '\n';
    return 1;
}

#include "mcr/app/experimental_league.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "navigation.hpp"

#include <stdexcept>

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace mcr::app::frontend {

namespace {

constexpr std::uint8_t frontend_course_count = 35U;
constexpr std::uint8_t frontend_courses_per_league = 5U;

// Microsoft C runtime rand().
std::uint32_t draw_course_random(FrontendNavigationState &state) noexcept {
    state.course_random_state = state.course_random_state * 214013U + 2531011U;
    return (state.course_random_state >> 16U) & 0x7fffU;
}

} // namespace

// "<" and ">" walk through all tracks, "<<" and ">>" through the blocks of the
// list. Before the first block comes League G.
FrontendTransitionResult Navigation::experimental_league(const ExperimentalLeague &league) {
    auto &view = state.experimental;
    const auto count = league.tracks.size();
    const std::size_t current = std::min<std::size_t>(view.track, count - 1U);
    const auto blocks = experimental_blocks(league);
    const auto block =
        std::ranges::find_if(blocks, [&](const auto &part) { return part.has(current); });
    std::size_t next = current;
    if (action >= FrontendAction::experimental_track_1 &&
        action <= FrontendAction::experimental_track_30) {
        next = static_cast<std::size_t>(action) -
               static_cast<std::size_t>(FrontendAction::experimental_track_1);
        if (next >= count) return result(FrontendTransitionStatus::ignored);
    } else {
        switch (action) {
        case FrontendAction::course_previous_stage: next = current > 0U ? current - 1U : 0U; break;
        case FrontendAction::course_next_stage: next = std::min(current + 1U, count - 1U); break;
        case FrontendAction::course_previous_league:
            if (block == blocks.begin() || block == blocks.end()) {
                view.open = false;
                state.selected_course = frontend_course_count - frontend_courses_per_league;
                ++state.course_preview_restarts;
                return result(FrontendTransitionStatus::selection_updated);
            }
            next = std::prev(block)->first;
            break;
        case FrontendAction::course_next_league:
            if (block != blocks.end())
                next = (std::next(block) == blocks.end() ? block : std::next(block))->first;
            break;
        case FrontendAction::course_random: next = draw_course_random(state) % count; break;
        case FrontendAction::confirm_selected_course:
            view.track = static_cast<std::uint8_t>(current);
            state.screen = FrontendScreen::time_trial_race;
            return changed(FrontendEffect::launch_time_trial);
        case FrontendAction::cancel_course_selector:
            state.confirmation_return = FrontendScreen::course_selector;
            state.screen = FrontendScreen::exit_confirmation;
            return changed();
        default: return result(FrontendTransitionStatus::not_modelled);
        }
    }
    if (next == current) return result(FrontendTransitionStatus::ignored);
    view.track = static_cast<std::uint8_t>(next);
    ++state.course_preview_restarts;
    return result(FrontendTransitionStatus::selection_updated);
}

FrontendTransitionResult Navigation::course_selector() {
    if (const auto *league = frontend_experimental_league(state))
        return experimental_league(*league);
    if (frontend_fun_course_selector(state)) {
        // RVA 0x4fdd..0x4505c, 0x51c7..0x5247: "<" and ">" stop at the
        // ends without restarting the preview. The league arrows are
        // disabled. RVA 0x5267..0x52bc: Random draws the track only.
        auto next = state.selected_fun_track;
        if (action == FrontendAction::course_previous_stage ||
            action == FrontendAction::course_next_stage) {
            if (action == FrontendAction::course_previous_stage && next > 0U)
                --next;
            else if (action == FrontendAction::course_next_stage &&
                     next + 1U < frontend_fun_track_count)
                ++next;
            else
                return result(FrontendTransitionStatus::ignored);
        } else if (action == FrontendAction::course_random) {
            next = static_cast<std::uint8_t>(draw_course_random(state) % frontend_fun_track_count);
        } else if (action == FrontendAction::course_previous_league ||
                   action == FrontendAction::course_next_league) {
            return result(FrontendTransitionStatus::ignored);
        }
        if (action == FrontendAction::course_previous_stage ||
            action == FrontendAction::course_next_stage ||
            action == FrontendAction::course_random) {
            state.selected_fun_track = next;
            ++state.course_preview_restarts;
            return result(FrontendTransitionStatus::selection_updated);
        }
    }
    if (action == FrontendAction::course_previous_stage ||
        action == FrontendAction::course_next_stage ||
        action == FrontendAction::course_previous_league ||
        action == FrontendAction::course_next_league) {
        const auto current = state.selected_course;
        const auto league = static_cast<std::uint8_t>(current / frontend_courses_per_league);
        const auto stage = static_cast<std::uint8_t>(current % frontend_courses_per_league);
        auto next = current;
        if (action == FrontendAction::course_previous_stage && stage > 0U) {
            --next;
        } else if (action == FrontendAction::course_next_stage &&
                   stage + 1U < frontend_courses_per_league &&
                   current + 1U < frontend_course_count) {
            ++next;
        } else if (action == FrontendAction::course_previous_league) {
            // The stage resets even when the league is already clamped.
            // Original: 0x405066..0x40508a.
            next = static_cast<std::uint8_t>((league > 0U ? league - 1U : 0U) *
                                             frontend_courses_per_league);
        } else if (action == FrontendAction::course_next_league) {
            // Original: 0x40510b..0x405156. Normal seven-league mode.
            const auto last_league = frontend_course_count / frontend_courses_per_league - 1U;
            if (league == last_league && state.experimental.league && !state.local_mode_session &&
                !state.network_session) {
                state.experimental.open = true;
                state.experimental.track = 0U;
                ++state.course_preview_restarts;
                return result(FrontendTransitionStatus::selection_updated);
            }
            next = static_cast<std::uint8_t>((league < last_league ? league + 1U : last_league) *
                                             frontend_courses_per_league);
        }
        // The league buttons restart the preview even when clamped.
        const bool league_button = action == FrontendAction::course_previous_league ||
                                   action == FrontendAction::course_next_league;
        if (next == current && !league_button) {
            return result(FrontendTransitionStatus::ignored);
        }
        state.selected_course = next;
        ++state.course_preview_restarts;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::course_random) {
        // Stage first, then league, as in the original; a repeat of the
        // current course is possible (see FRONTEND-PREVIEW-TIMING.md).
        const auto stage = draw_course_random(state) % frontend_courses_per_league;
        const auto league =
            draw_course_random(state) % (frontend_course_count / frontend_courses_per_league);
        state.selected_course =
            static_cast<std::uint8_t>(league * frontend_courses_per_league + stage);
        ++state.course_preview_restarts;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::confirm_selected_course) {
        if (frontend_fun_course_selector(state) && !state.network_session &&
            state.local_player_count == 1U &&
            frontend_fun_world_resource(state.selected_fun_track)) {
            // Start an offline local Fun session; the native race loop owns its rules.
            state.screen = FrontendScreen::time_trial_race;
            return changed(FrontendEffect::launch_fun_sandbox);
        }
        if (state.local_mode_session && !state.network_session &&
            state.split_screen_mode == SplitScreenMode::versus && state.local_player_count == 1U) {
            state.screen = FrontendScreen::time_trial_race;
            return changed(FrontendEffect::launch_versus);
        }
        if (state.local_mode_session) {
            // Other local rosters and network play remain unsupported.
            state.notice_return = FrontendScreen::course_selector;
            state.screen = FrontendScreen::unsupported_mode_notice;
            return changed(FrontendEffect::launch_unsupported_championship);
        }
        state.screen = FrontendScreen::time_trial_race;
        return changed(FrontendEffect::launch_time_trial);
    }
    if (action == FrontendAction::cancel_course_selector) {
        state.confirmation_return = FrontendScreen::course_selector;
        state.screen = FrontendScreen::exit_confirmation;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::unsupported_mode_notice() {
    if (action == FrontendAction::confirm_unsupported_boundary) {
        state.screen = state.notice_return;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::championship_race() {
    if (action == FrontendAction::championship_race_escape) {
        state.screen = FrontendScreen::championship_pause;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::championship_pause() {
    if (action == FrontendAction::championship_pause_cancel_race) {
        state.screen = FrontendScreen::race_results;
        return changed();
    }
    if (action == FrontendAction::championship_pause_resume) {
        state.screen = FrontendScreen::championship_race;
        return changed();
    }
    return result(FrontendTransitionStatus::unresolved);
}

FrontendTransitionResult Navigation::race_results() {
    if (action == FrontendAction::championship_results_ok) {
        if (!state.post_race.fun_result || state.lan.live) {
            // 0x43736e..95 starts in participant order and only swaps
            // strictly smaller cumulative scores.
            auto &rows = state.post_race.rows;
            for (auto &row : rows) row.points = row.rating_points;
            std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
                if (a.points != b.points) return a.points > b.points;
                return a.participant < b.participant;
            });
        }
        state.screen = FrontendScreen::overall_rating;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::overall_rating() {
    if (action == FrontendAction::overall_rating_ok) {
        if (state.post_race.versus_result) {
            state.post_race = {};
            state.screen = FrontendScreen::championship_menu;
            return changed();
        }
        if (state.post_race.fun_result) {
            state.post_race = {};
            state.screen = FrontendScreen::course_selector;
            return changed();
        }
        auto &report = state.post_race;
        if (report.promotion) {
            if (!stage_championship_promotion(state, *report.promotion))
                throw std::logic_error("invalid Championship promotion");
            report.promotion.reset();
        }
        if (!report.eliminated.empty()) {
            state.screen = FrontendScreen::not_qualified;
            return changed();
        }
        if (report.outcome == PostRaceOutcome::winner) {
            state.screen = FrontendScreen::main_menu;
            return changed();
        }
        state.screen = state.post_race.outcome == PostRaceOutcome::not_qualified
                           ? FrontendScreen::not_qualified
                       : state.post_race.outcome == PostRaceOutcome::new_league
                           ? FrontendScreen::new_league
                           : FrontendScreen::championship_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::not_qualified() {
    if (action == FrontendAction::not_qualified_ok) {
        auto &report = state.post_race;
        if (++report.failure_index < report.eliminated.size()) return changed();
        state.screen = report.outcome == PostRaceOutcome::new_league
                           ? FrontendScreen::new_league : FrontendScreen::main_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::new_league() {
    if (action == FrontendAction::new_league_ok) {
        state.screen = FrontendScreen::championship_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::time_trial_race() {
    if (action == FrontendAction::escape_from_time_trial) {
        state.screen = FrontendScreen::time_trial_pause;
        return changed();
    }
    if (action == FrontendAction::finish_time_trial) {
        state.screen = FrontendScreen::course_selector;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::time_trial_pause() {
    if (action == FrontendAction::pause_resume) {
        state.screen = FrontendScreen::time_trial_race;
        return changed(FrontendEffect::resume_time_trial);
    }
    if (action == FrontendAction::pause_start_again) {
        state.screen = FrontendScreen::time_trial_race;
        return changed(FrontendEffect::restart_time_trial);
    }
    if (action == FrontendAction::pause_cancel_race) {
        // The later reference sample shows the course selector. The
        // intermediate transition interval has not been captured.
        state.screen = FrontendScreen::course_selector;
        return changed(FrontendEffect::abandon_time_trial);
    }
    if (action == FrontendAction::pause_quit) {
        // No separate Quit control was visible in the sampled English
        // Pause menu, so this objective-required route stays unresolved.
        return result(FrontendTransitionStatus::unresolved);
    }
    return result(FrontendTransitionStatus::not_modelled);
}

} // namespace mcr::app::frontend

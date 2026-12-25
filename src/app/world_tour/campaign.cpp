#include "mcr/app/world_tour/campaign.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace mcr::app::world_tour {
namespace {

Progress &entry(Campaign &campaign, const World &world) {
    const auto found = std::find_if(campaign.worlds.begin(), campaign.worlds.end(),
                                    [&](const auto &one) { return one.id == world.id; });
    if (found != campaign.worlds.end()) return *found;
    return campaign.worlds.emplace_back(Progress{world.id, false, {}});
}

Record &record_of(Progress &progress, const World &world) {
    const auto configuration = world.configuration();
    const auto found =
        std::find_if(progress.records.begin(), progress.records.end(),
                     [&](const auto &one) { return one.configuration == configuration; });
    if (found != progress.records.end()) return *found;
    return progress.records.emplace_back(Record{configuration, 0, 0, {}, {}});
}

bool improve(BestTime &best, std::uint32_t ticks, const RaceOutcome &outcome) {
    if (ticks == 0 || (best.ticks != 0 && ticks >= best.ticks)) return false;
    const bool beaten = best.ticks != 0;
    best = {ticks, outcome.vehicle, outcome.date};
    return beaten;
}

std::int32_t share(std::int32_t amount, std::uint8_t percent) noexcept {
    return static_cast<std::int32_t>(std::int64_t{std::max(amount, 0)} * percent / 100);
}

bool rewarded(const Campaign &campaign, const League &league) {
    return std::find(campaign.leagues.begin(), campaign.leagues.end(), league.id) !=
           campaign.leagues.end();
}

} // namespace

const Progress *Campaign::progress(std::string_view world) const noexcept {
    const auto found = std::find_if(worlds.begin(), worlds.end(),
                                    [&](const auto &one) { return one.id == world; });
    return found == worlds.end() ? nullptr : &*found;
}

const Record *Campaign::record(const World &world) const noexcept {
    const auto *entry = progress(world.id);
    if (!entry) return nullptr;
    const auto configuration = world.configuration();
    const auto found =
        std::find_if(entry->records.begin(), entry->records.end(),
                     [&](const auto &one) { return one.configuration == configuration; });
    return found == entry->records.end() ? nullptr : &*found;
}

Campaign begin(const Content &content, simulation::CpuDifficulty difficulty,
               const VehicleLoadout &car, std::uint8_t paint, std::int32_t credits) {
    Campaign campaign;
    campaign.difficulty = difficulty;
    campaign.credits = std::clamp(credits, 0, credit_limit);
    campaign.car = car;
    campaign.paint = paint;
    if (const auto *first = find(content, {0, 0})) (void)entry(campaign, *first);
    return campaign;
}

bool completed(const Content &content, const Campaign &campaign, std::size_t league) {
    if (league >= content.leagues.size()) return false;
    const auto &definition = content.leagues[league];
    // A world that a later version adds does not take the league away again.
    return rewarded(campaign, definition) ||
           completed_worlds(content, campaign, league) == definition.worlds.size();
}

WorldState state(const Content &content, const Campaign &campaign, WorldRef ref) {
    const auto *world = find(content, ref);
    if (!world) return WorldState::locked;
    if (const auto *progress = campaign.progress(world->id))
        return progress->completed ? WorldState::completed : WorldState::unlocked;
    // The world before it, or the league before that. This also opens what a
    // later version appends to a campaign that was finished.
    const bool reached =
        ref.world != 0
            ? state(content, campaign, {ref.league, static_cast<std::uint8_t>(ref.world - 1U)}) ==
                  WorldState::completed
            : ref.league == 0 || completed(content, campaign, ref.league - 1U);
    return reached ? WorldState::unlocked : WorldState::locked;
}

bool open(const Content &content, const Campaign &campaign, std::size_t league) {
    if (league >= content.leagues.size()) return false;
    for (std::size_t i = 0; i < content.leagues[league].worlds.size(); ++i)
        if (state(content, campaign,
                  {static_cast<std::uint8_t>(league), static_cast<std::uint8_t>(i)}) !=
            WorldState::locked)
            return true;
    return false;
}

std::size_t completed_worlds(const Content &content, const Campaign &campaign,
                             std::optional<std::size_t> league) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < content.leagues.size(); ++i) {
        if (league && *league != i) continue;
        for (const auto &world : content.leagues[i].worlds) {
            const auto *progress = campaign.progress(world.id);
            count += progress && progress->completed;
        }
    }
    return count;
}

std::optional<WorldRef> next(const Content &content, const Campaign &campaign) {
    for (std::size_t i = 0; i < content.leagues.size(); ++i)
        for (std::size_t j = 0; j < content.leagues[i].worlds.size(); ++j) {
            const WorldRef ref{static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(j)};
            if (state(content, campaign, ref) == WorldState::unlocked) return ref;
        }
    return std::nullopt;
}

bool met(const Objective &objective, const RaceOutcome &outcome) noexcept {
    if (!outcome.finished) return false;
    switch (objective.kind) {
    case Objective::Kind::finish: return true;
    case Objective::Kind::place: return outcome.place != 0 && outcome.place <= objective.places;
    }
    return false;
}

Settlement settle(const Content &content, Campaign &campaign, WorldRef ref, RaceOutcome outcome) {
    const auto *world = find(content, ref);
    if (!world || state(content, campaign, ref) == WorldState::locked)
        throw std::logic_error("a race in a locked world");
    if (!outcome.finished || outcome.place == 0)
        throw std::logic_error("a World Tour race without a result");
    Settlement result;
    result.world = ref;
    result.outcome = std::move(outcome);
    const auto &race = result.outcome;

    // Records do not depend on the objective.
    auto &progress = entry(campaign, *world);
    auto &record = record_of(progress, *world);
    ++record.races;
    result.new_place = record.best_place != 0 && race.place < record.best_place;
    if (record.best_place == 0 || result.new_place) record.best_place = race.place;
    result.new_time = improve(record.race, race.race_ticks, race);
    result.new_lap = improve(record.lap, race.best_lap, race);

    result.objective_met = met(world->objective, race);
    result.credits = campaign.credits;
    if (!result.objective_met) return result;

    if (progress.completed) {
        result.race_money = share(race.earnings(), world->rewards.replay_percent);
        result.replay_bonus = world->rewards.replay_bonus;
    } else {
        result.first_completion = true;
        result.race_money = std::max(race.earnings(), 0);
        result.completion_reward = world->rewards.first_completion;
        progress.completed = true; // `progress` ends here: opening a world moves the list
        const auto &league = content.leagues[ref.league];
        if (!rewarded(campaign, league) &&
            completed_worlds(content, campaign, ref.league) == league.worlds.size()) {
            result.league_completed = true;
            result.league_reward = league.completion_reward;
            campaign.leagues.push_back(league.id);
        }
        // Whatever has become open now, stays open.
        for (std::size_t i = 0; i < content.leagues.size(); ++i)
            for (std::size_t j = 0; j < content.leagues[i].worlds.size(); ++j) {
                const WorldRef other{static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(j)};
                const auto &definition = content.leagues[i].worlds[j];
                if (campaign.progress(definition.id) ||
                    state(content, campaign, other) == WorldState::locked)
                    continue;
                (void)entry(campaign, definition);
                if (!result.opened) result.opened = other;
            }
        result.campaign_completed = !next(content, campaign).has_value();
    }
    campaign.credits = result.credits = static_cast<std::int32_t>(
        std::min<std::int64_t>(std::int64_t{campaign.credits} + result.paid(), credit_limit));
    return result;
}

} // namespace mcr::app::world_tour

#include "mcr/app/stats_keeper.hpp"

#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/app/stats_view.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <utility>

#ifdef _WIN32
#include <stdlib.h>
#else
extern char **environ;
#endif

namespace mcr::app {
namespace {

StatValue positive(std::int64_t value) noexcept {
    return value > 0 ? static_cast<StatValue>(value) : 0U;
}

// Only the original Championship and the World Tour can be continued after the
// game was closed, and the Championship only from the start of a league.
constexpr std::array kept_in_memory{StatCampaign::championship, StatCampaign::split_screen,
                                    StatCampaign::lan};

} // namespace

std::optional<StatPurse> stat_purse(const FrontendNavigationState &state,
                                    const RaceSession &races) {
    if (state.tour.session != TourSession::none) return StatPurse{StatCampaign::tour};
    if (state.lan.live || state.local_mode_session) {
        if (state.split_screen_mode == SplitScreenMode::fun) return std::nullopt;
        if (state.split_screen_mode == SplitScreenMode::versus) return StatPurse{};
        if (state.lan.live) return StatPurse{StatCampaign::lan};
    }
    const auto &game = races.championship();
    if (!game) return std::nullopt;
    return StatPurse{game->progress.mode == simulation::ChampionshipMode::local
                         ? StatCampaign::split_screen
                         : StatCampaign::championship};
}

StatLedger stat_purchase(const VehicleLoadout &before, std::int32_t credits_before,
                         const VehicleLoadout &after, std::int32_t credits_after, bool dealer) {
    StatLedger money;
    const auto cost = std::int64_t{credits_before} - credits_after;
    if (dealer) {
        // The price of the new car, less what the old one brings in.
        if (after.model >= stat_vehicle_count || (cost == 0 && before == after)) return money;
        const std::int64_t price = frontend_vehicle_prices[after.model];
        money.vehicles = positive(price);
        money.bought[after.model] = 1;
        if (price > cost && before.model < stat_vehicle_count) {
            money.sold_vehicles = positive(price - cost);
            money.sold[before.model] = 1;
        }
        return money;
    }
    const bool upgrade = before.motor != after.motor || before.armor != after.armor ||
                         before.tires != after.tires;
    if (cost < 0) money.sold_equipment = positive(-cost);
    else (upgrade ? money.upgrades : money.equipment) = positive(cost);
    return money;
}

StatPay stat_pay(const RaceLaunch &race, std::span<const RaceStats::Seat> seats, RaceExit exit,
                 std::int32_t credits) {
    StatPay pay;
    const auto &record = race.record;
    if (record.circuit) pay.campaign = StatCampaign::tour;
    // A World Tour race also counts when the window is closed after the finish.
    const bool ended = exit == RaceExit::finished || exit == RaceExit::cancelled ||
                       (record.circuit && exit == RaceExit::window_closed);
    if (!ended) return pay;
    if (record.championship)
        pay.campaign = record.network     ? StatCampaign::lan
                       : record.championship->progress.mode == simulation::ChampionshipMode::local
                           ? StatCampaign::split_screen
                           : StatCampaign::championship;
    for (const auto &seat : seats)
        for (const auto &entry : record.circuit_finish)
            if (entry.participant == seat.row) {
                const auto held =
                    record.championship ? record.championship->progress.ledger.at(seat.row).credits
                    : record.network    ? record.network->setup.drivers.at(seat.row).credits
                                        : credits;
                pay.rows.push_back({seat.row, entry.award,
                                    static_cast<std::int32_t>(held + entry.award.credits())});
            }
    return pay;
}

DriverStats stat_reward(const StatPay &pay, const StatPay::Row &row,
                        const PostRaceReport &report) {
    DriverStats stats;
    // Fields 4 to 7 of the original's result row are the credits.
    const auto &fields = row.award.breakdown.fields;
    StatLedger money;
    money.pickups = positive(fields[4]);
    money.kills = positive(fields[5]);
    money.lappings = positive(fields[6]);
    money.places = positive(fields[7]);
    stats.totals.best_reward = money.earned();
    stats.totals.highest_balance = positive(row.balance);
    if (!pay.campaign) {
        stats.settled = money;
        return stats;
    }
    const auto campaign = *pay.campaign;
    const auto i = static_cast<std::size_t>(campaign);
    auto &season = stats.seasons[i];
    stats.pending[i] = money;
    stats.totals.best_league = report.league + 1U;
    if (row.row < report.eliminated_rows.size() && report.eliminated_rows[row.row]) {
        season.failed = 1;
        stats.close(campaign, StatClose::lost);
    } else if (report.outcome == PostRaceOutcome::new_league ||
               report.outcome == PostRaceOutcome::winner) {
        season.qualified = 1;
        if (report.outcome == PostRaceOutcome::winner) {
            season.won = 1;
            stats.totals.moon_titles = 1; // the last league is on the Moon
        }
        stats.close(campaign, StatClose::settled);
    }
    return stats;
}

DriverStats stat_reward(const StatPay::Row &row, const world_tour::Settlement &settled) {
    DriverStats stats;
    const auto &fields = row.award.breakdown.fields;
    const std::int64_t earned = settled.outcome.earnings();
    // A replay pays a share of everything. Rounding goes to the place.
    const auto share = [&](std::int32_t part) {
        return earned > 0 ? positive(std::int64_t{part} * settled.race_money / earned) : 0U;
    };
    auto &money = stats.settled;
    money.pickups = share(fields[4]);
    money.kills = share(fields[5]);
    money.lappings = share(fields[6]);
    money.places = positive(settled.race_money -
                            static_cast<std::int64_t>(money.pickups + money.kills + money.lappings));
    money.rewards = positive(std::int64_t{settled.paid()} - settled.race_money);
    stats.totals.best_reward = money.earned();
    stats.totals.highest_balance = positive(settled.credits);
    stats.totals.best_league = settled.world.league + 1U;
    // What the Championship Tour had not settled belongs to the driver now.
    stats.close(StatCampaign::tour, StatClose::settled);
    auto &season = stats.seasons[static_cast<std::size_t>(StatCampaign::tour)];
    season.qualified = settled.league_completed;
    season.won = settled.campaign_completed;
    return stats;
}

DriverStats imported_records(const FrontendNavigationState &state, std::size_t driver) {
    DriverStats stats;
    const auto &name = state.driver_names.at(driver);
    if (name.empty() ||
        std::count(state.driver_names.begin(), state.driver_names.end(), name) != 1)
        return stats;
    const auto courses = std::min(state.course_record_ticks.size(), stat_course_count);
    for (std::size_t i = 0; i < courses; ++i)
        if (state.course_record_ticks[i] > 0 && state.course_record_drivers[i] == name)
            stats.offer({static_cast<std::uint8_t>(i), 1, StatMode::time_trial,
                         StatTime::unknown_vehicle,
                         static_cast<std::uint32_t>(state.course_record_ticks[i]), 0, true});
    return stats;
}

bool stats_collected(std::span<const std::string_view> environment) noexcept {
    bool testing = false;
    for (const auto entry : environment) {
        const auto name = entry.substr(0, entry.find('='));
        if (entry == "MCR_QA_DRIVER_STATS=1") return true;
        testing = testing || name.starts_with("MCR_QA_") || name.starts_with("MCR_DEBUG_") ||
                  name == "MCR_LAN_INPUTS" || name == "MCR_LAN_FAST" || name == "MCR_LAN_STRICT";
    }
    return !testing;
}

bool stats_collected() {
    std::vector<std::string_view> entries;
#ifdef _WIN32
    char **entry = _environ;
#else
    char **entry = environ;
#endif
    for (; entry && *entry; ++entry) entries.emplace_back(*entry);
    return stats_collected(entries);
}

StatsKeeper::StatsKeeper(const std::filesystem::path &profile, bool collect)
    : store_(driver_stats_file(profile)), collect_(collect) {}

bool StatsKeeper::open(FrontendNavigationState &state, std::span<const std::byte> profile) {
    if (!store_.open(stat_drivers(profile), stat_now())) return false;
    state.stats.drivers = store_.file().histories;
    for (std::size_t i = 0; i < state.stats.drivers.size(); ++i) {
        if (store_.unknown()[i] && state.stats.drivers[i])
            if (const auto records = imported_records(state, i); !records.empty())
                add(state, i, records);
    }
    show(state);
    names_ = state.driver_names;
    for (std::size_t i = 0; i < ids_.size(); ++i)
        ids_[i] = state.stats.drivers[i] ? state.stats.drivers[i]->id : std::string{};
    return true;
}

void StatsKeeper::add(FrontendNavigationState &state, std::size_t slot, const DriverStats &delta) {
    if (!collect_ || slot >= state.stats.drivers.size() || !state.stats.drivers[slot] ||
        delta.empty())
        return;
    auto &history = state.stats.drivers[slot];
    store_.add(history->id, delta);
    history = store_.view(*history);
    changed_ = true;
}

StatsKeeper::Before StatsKeeper::before(const FrontendNavigationState &state) {
    return {state.screen, frontend_active_driver_slot(state), state.loadout,
            state.championship_credits};
}

void StatsKeeper::acted(FrontendNavigationState &state, const RaceSession &races,
                        const Before &before, FrontendAction action) {
    using S = FrontendScreen;
    if (action == FrontendAction::stats_take_over_yes) {
        take_over(state, state.stats.driver);
        return;
    }
    const bool first_car = before.screen == S::vehicle_selector;
    const bool dealer = first_car || before.screen == S::championship_car_selector;
    if (dealer ? action != FrontendAction::buy_selected_vehicle
               : before.screen != S::championship_garage)
        return;
    if (before.car == state.loadout && before.credits == state.championship_credits) return;
    const auto purse = stat_purse(state, races);
    if (!purse) return;
    const auto money = stat_purchase(before.car, before.credits, state.loadout,
                                     state.championship_credits, dealer);
    DriverStats delta;
    delta.totals.highest_balance = positive(before.credits);
    if (purse->campaign) {
        const auto i = static_cast<std::size_t>(*purse->campaign);
        // The World Tour takes nothing back, so its money counts at once.
        const bool kept = *purse->campaign == StatCampaign::tour;
        if (first_car || kept)
            delta.close(*purse->campaign, kept ? StatClose::settled : StatClose::lost);
        if (first_car) delta.seasons[i].started = 1;
        (kept ? delta.settled : delta.pending[i]) = money;
    } else {
        delta.settled = money;
    }
    add(state, before.slot, delta);
}

void StatsKeeper::campaigns_ended(FrontendNavigationState &state) {
    for (const auto campaign : kept_in_memory) close(state, campaign);
}

void StatsKeeper::close(FrontendNavigationState &state, StatCampaign campaign) {
    for (std::size_t i = 0; i < state.stats.drivers.size(); ++i) {
        const auto &history = state.stats.drivers[i];
        if (!history || history->stats.pending[static_cast<std::size_t>(campaign)] == StatLedger{})
            continue;
        DriverStats delta;
        delta.close(campaign, StatClose::lost);
        add(state, i, delta);
    }
}

void StatsKeeper::raced(FrontendNavigationState &state, std::vector<RaceStats::Result> results,
                        const StatPay &pay, const PostRaceReport &report,
                        const world_tour::Settlement *world) {
    // A World Tour race that was not driven to the end never happened.
    if (pay.campaign == StatCampaign::tour && !world) return;
    for (auto &[row, driver, stats] : results) {
        if (driver >= state.stats.drivers.size() || !state.stats.drivers[driver]) continue;
        for (const auto &paid : pay.rows)
            if (paid.row == row)
                stats.merge(world ? stat_reward(paid, *world) : stat_reward(pay, paid, report));
        auto &session = session_[state.stats.drivers[driver]->id];
        stat_add(session, stat_sum(stats).play_ticks);
        if (session != 0) stats.totals.longest_session = session;
        add(state, driver, stats);
    }
}

void StatsKeeper::take_over(FrontendNavigationState &state, std::size_t slot) {
    const auto *earlier = stats_to_take_over(state, slot);
    if (!earlier || !state.stats.drivers[slot]) return;
    store_.adopt(earlier->history->id, state.stats.drivers[slot]->id);
    changed_ = true;
}

void StatsKeeper::show(FrontendNavigationState &state) const {
    for (auto &history : state.stats.drivers)
        if (history) history = store_.view(*history);
    state.stats.unclaimed =
        std::make_shared<const std::vector<StatUnclaimed>>(store_.file().unclaimed);
}

void StatsKeeper::write(FrontendNavigationState &state, std::span<const std::byte> profile) {
    if (!collect_) return;
    // Drivers that were created in the menus.
    for (std::size_t i = 0; i < state.stats.drivers.size(); ++i) {
        auto &history = state.stats.drivers[i];
        if (state.driver_names[i].empty()) history.reset();
        else if (!history)
            history = std::make_shared<const DriverHistory>(
                DriverHistory{new_stats_id(), stat_now(), {}});
    }
    if (!store_.commit({stat_drivers(profile), state.stats.drivers}))
        std::cerr << "could not write the driver statistics: " << store_.problem() << '\n';
    else
        changed_ = false;
    names_ = state.driver_names;
    for (std::size_t i = 0; i < ids_.size(); ++i)
        ids_[i] = state.stats.drivers[i] ? state.stats.drivers[i]->id : std::string{};
    show(state);
}

void StatsKeeper::save(FrontendNavigationState &state, std::span<const std::byte> profile) {
    if (state.screen == FrontendScreen::main_menu) campaigns_ended(state);
    bool same = !changed_ && names_ == state.driver_names;
    for (std::size_t i = 0; same && i < ids_.size(); ++i)
        same = ids_[i] == (state.stats.drivers[i] ? state.stats.drivers[i]->id : std::string{});
    if (!same) write(state, profile);
}

void StatsKeeper::close(FrontendNavigationState &state, std::span<const std::byte> profile) {
    campaigns_ended(state);
    // Also when only the profile changed, so that it is recognised again.
    write(state, profile);
}

} // namespace mcr::app

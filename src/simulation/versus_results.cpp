#include "mcr/simulation/versus_results.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <numeric>
#include <stdexcept>

namespace mcr::simulation {

std::int32_t VersusAward::credits() const noexcept {
    return add_circuit_score(extras, rank_credit);
}

void VersusResults::record_destruction(std::size_t victim, std::optional<std::size_t> source) {
    if (victim >= places_.size() || (source && *source >= places_.size()))
        throw std::out_of_range("invalid Versus damage participant");
    if (!source || places_[victim]) return;
    auto& count = destructions_[*source][victim];
    count = add_circuit_score(count, 1);
}

ChampionshipRaceResultRow VersusResults::championship_row(
    const VersusStanding& standing, std::uint32_t money_pickups) const {
    if (standing.participant >= places_.size() || standing.place >= places_.size())
        throw std::out_of_range("invalid race standing");
    // FUN_0041b1c0 tests only whether the victim's profile is -1 (human).
    std::array<std::int32_t, kChampionshipParticipantCapacity> profiles{};
    for (std::size_t i = 0; i < places_.size(); ++i)
        if (!computer_controlled_[i]) profiles[i] = -1;
    const auto id = standing.participant;
    const auto kills = circuit_kills(destructions_, id, std::span(profiles).first(places_.size()));
    // The Fun score at +0xaf4 is inactive during a circuit race.
    return compose_championship_race_row({
        kills.human, kills.cpu, 0,
        std::bit_cast<std::int32_t>(money_pickups), std::bit_cast<std::int32_t>(lap_passes(id)),
        standing.place});
}

VersusAward VersusResults::award(const VersusStanding& standing, std::uint32_t money_pickups) const {
    const auto breakdown = championship_row(standing, money_pickups);
    const auto& fields = breakdown.fields;
    const auto accidents = destructions_[standing.participant][standing.participant];
    const auto extras = add_circuit_score(add_circuit_score(fields[4], fields[5]), fields[6]);
    return {add_circuit_score(fields[0], fields[1]), accidents, extras,
            fields[7], fields[3], breakdown};
}

VersusResults::VersusResults(std::span<const bool> computer_controlled)
    : computer_controlled_(computer_controlled.begin(), computer_controlled.end()),
      places_(computer_controlled.size()), ranks_(computer_controlled.size()) {
    std::iota(ranks_.begin(), ranks_.end(), 0U);
    if (computer_controlled.empty() || computer_controlled.size() > 8U) {
        throw std::invalid_argument("Versus roster must contain between one and eight drivers");
    }
    expected_human_finishers_ = static_cast<std::size_t>(std::count(
        computer_controlled_.begin(), computer_controlled_.end(), false));
    if (expected_human_finishers_ == 0U) {
        throw std::invalid_argument("Versus roster must contain a human driver");
    }
}

void VersusResults::retire(std::size_t id) {
    auto &place = places_.at(id);
    if (place || race_finished_)
        return;
    // Normal finishers consume the lowest free places, retirees the highest.
    place = places_.size() - ++retired_;
    if (!computer_controlled_[id])
        ++human_finishers_;
}

void VersusResults::update(std::span<const VersusResultDriverState> drivers) {
    if (drivers.size() != computer_controlled_.size()) {
        throw std::invalid_argument("Versus result update has a different roster size");
    }
    if (race_finished_) {
        last_lap_pass_count_ = 0U;
        return;
    }
    last_lap_pass_count_ = 0U;

    // 0x42068a..0x4206d7, 0x420a10..0x420a88. The previous rank
    // determines input order. Swapping each smaller key into the current
    // position can invert tied rows, unlike a stable sort.
    std::array<std::size_t, 8> order{};
    std::array<std::int32_t, 8> key{};
    for (std::size_t i = 0; i < drivers.size(); ++i) {
        const auto& d = drivers[i];
        const auto laps = std::uint32_t(d.laps_required) - std::uint32_t(d.laps_started);
        key[i] = std::bit_cast<std::int32_t>(laps * 1'000'000U + std::uint32_t(d.route_remaining));
        order[ranks_[i]] = i;
    }
    for (std::size_t i = 0; i < drivers.size(); ++i) {
        for (std::size_t j = i + 1; j < drivers.size(); ++j)
            if (key[order[i]] > key[order[j]]) std::swap(order[i], order[j]);
        ranks_[order[i]] = i;
        // 0x420a88..99 writes rank[order[i]], then copies rank[i] to
        // driver i. Later writes do not retroactively update this byte.
        events_[i].sound_rank = static_cast<std::uint8_t>(ranks_[i]);
        // 0x420aba..0x420af8. A new maximum whole-lap lead over an active
        // (non-retired) opponent generates one event 2, even on a larger jump.
        auto& row = events_[i];
        for (std::size_t j = 0; j < drivers.size(); ++j) {
            if (i == j) continue;
            const auto gap = std::bit_cast<std::int32_t>(std::uint32_t(key[j]) - std::uint32_t(key[i]));
            const auto lead = gap / 1'000'000;
            if (lead <= row.lap_leads[j]) continue;
            // 0x420ae7..0x420aee: skip retired/disconnected opponents (car[j]+0xb0a != 0)
            // without updating pair_max[i][j] or firing event 2.
            if (drivers[j].retired) continue;
            row.lap_leads[j] = lead;
            ++row.passes;
            last_lap_passes_[last_lap_pass_count_++] = {i, j, lead};
        }
    }

    for (std::size_t i = 0; i < drivers.size(); ++i) {
        const auto& driver = drivers[i];
        if (places_[i].has_value()) continue;

        // FUN_00421320, VA 0x42135b..0x421370: the driver is classified when
        // completed laps (+0xac4) reach the requested count (+0xac8), or when
        // its finish-lock byte (+0xad3) is already set.
        if (driver.laps_started < driver.laps_required && !driver.finish_lock) continue;

        places_[i] = next_place_++;
        if (!computer_controlled_[i]) ++human_finishers_;
    }

    // The setup counts non-controller rows in coordinator +0x41004. The
    // completion routine increments +0x41008 only for rows without controller
    // flag bit 2. Once those counts match, Versus runs for another 600 updates.
    if (human_finishers_ >= expected_human_finishers_ && runout_remaining_ > 0U) {
        --runout_remaining_;
        race_finished_ = runout_remaining_ == 0U;
    }
}

std::vector<VersusStanding> VersusResults::standings() const {
    std::vector<VersusStanding> result;
    result.reserve(next_place_ + retired_);
    for (std::size_t i = 0; i < places_.size(); ++i) {
        if (places_[i]) result.push_back({i, *places_[i], computer_controlled_[i]});
    }
    std::sort(result.begin(), result.end(), [](const VersusStanding& lhs,
                                               const VersusStanding& rhs) {
        return lhs.place < rhs.place;
    });
    return result;
}

std::vector<VersusStanding> VersusResults::result_rows(bool cancelled) const {
    std::array<ChampionshipRaceOrderParticipant, kChampionshipParticipantCapacity> participants{};
    for (std::size_t i = 0; i < places_.size(); ++i)
        participants[i] = {static_cast<std::int32_t>(ranks_[i]),
                           places_[i] ? static_cast<std::int32_t>(*places_[i]) : -1,
                           computer_controlled_[i] ? 2U : 0U};
    const auto order = rebuild_championship_race_order(
        std::span(participants).first(places_.size()), cancelled);
    std::vector<VersusStanding> rows;
    rows.reserve(places_.size());
    for (std::size_t place = 0; place < places_.size(); ++place) {
        const auto id = static_cast<std::size_t>(order[place]);
        rows.push_back({id, place, computer_controlled_.at(id)});
    }
    return rows;
}

} // namespace mcr::simulation

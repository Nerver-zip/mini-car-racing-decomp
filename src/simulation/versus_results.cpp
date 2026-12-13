#include "mcr/simulation/versus_results.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <numeric>
#include <stdexcept>

namespace mcr::simulation {

std::int32_t VersusAward::credits() const noexcept {
    return std::bit_cast<std::int32_t>(std::uint32_t(extras) + std::uint32_t(rank_credit));
}

void VersusResults::record_destruction(std::size_t victim, std::optional<std::size_t> source) {
    if (victim >= places_.size() || (source && *source >= places_.size()))
        throw std::out_of_range("invalid Versus damage participant");
    if (!source || places_[victim]) return;
    auto& row = events_[*source];
    if (*source == victim) ++row.accidents;
    else ++row.kills;
}

VersusAward VersusResults::award(const VersusStanding& standing, std::uint32_t money_pickups) const {
    constexpr std::array points{1000, 600, 400, 300, 200, 100, 0, 0};
    if (standing.participant >= places_.size() || standing.place >= places_.size())
        throw std::out_of_range("invalid Versus standing");
    const auto& row = events_[standing.participant];
    const auto extras = 100U * money_pickups + 150U * row.kills + 500U * row.passes;
    return {std::bit_cast<std::int32_t>(row.kills), std::bit_cast<std::int32_t>(row.accidents),
            std::bit_cast<std::int32_t>(extras), 1600 - 200 * static_cast<int>(standing.place),
            points[standing.place]};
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

void VersusResults::update(std::span<const VersusResultDriverState> drivers) {
    if (drivers.size() != computer_controlled_.size()) {
        throw std::invalid_argument("Versus result update has a different roster size");
    }
    if (race_finished_) return;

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
        // 0x420aba..0x420af8. A new maximum whole-lap lead over
        // this opponent generates one event 2, even on a larger jump.
        auto& row = events_[i];
        for (std::size_t j = 0; j < drivers.size(); ++j) {
            const auto gap = std::bit_cast<std::int32_t>(std::uint32_t(key[j]) - std::uint32_t(key[i]));
            const auto lead = gap / 1'000'000;
            if (lead > row.lap_leads[j]) {
                row.lap_leads[j] = lead;
                ++row.passes;
            }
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
    result.reserve(next_place_);
    for (std::size_t i = 0; i < places_.size(); ++i) {
        if (places_[i]) result.push_back({i, *places_[i], computer_controlled_[i]});
    }
    std::sort(result.begin(), result.end(), [](const VersusStanding& lhs,
                                               const VersusStanding& rhs) {
        return lhs.place < rhs.place;
    });
    return result;
}

std::vector<VersusStanding> VersusResults::result_rows() const {
    auto rows = standings();
    for (std::size_t i = 0; i < places_.size(); ++i) {
        if (!places_[i]) rows.push_back({i, ranks_[i], computer_controlled_[i]});
    }
    std::sort(rows.begin() + next_place_, rows.end(),
              [](auto lhs, auto rhs) { return lhs.place < rhs.place; });
    for (std::size_t i = next_place_; i < rows.size(); ++i) rows[i].place = i;
    return rows;
}

} // namespace mcr::simulation

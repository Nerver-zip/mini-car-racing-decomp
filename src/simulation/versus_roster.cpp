#include "mcr/simulation/versus_roster.hpp"

#include "mcr/simulation/cpu_parameters.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {
namespace {

constexpr std::uint32_t kLcgMultiplier = 214013U;
constexpr std::uint32_t kLcgIncrement = 2531011U;
constexpr std::uint32_t kProfileSite = 0x00419254U;
constexpr std::uint32_t kFrontSite = 0x0041b867U;
constexpr std::uint32_t kRearSite = 0x0041b978U;
constexpr std::uint32_t kShuffleSite = 0x0041bb62U;
constexpr std::uint32_t kTireSwapSite = 0x0041bc52U;

struct Rng {
    std::uint32_t state{};
    [[nodiscard]] OriginalVersusSetupDraw draw(std::uint32_t site) noexcept {
        const auto before = state;
        state = state * kLcgMultiplier + kLcgIncrement;
        return {site, before, (state >> 16U) & 0x7fffU, state};
    }
};

[[nodiscard]] std::uint32_t seeded_state(std::uint32_t raw_seed) noexcept {
    return raw_seed * kLcgMultiplier + kLcgIncrement;
}

[[nodiscard]] std::size_t random_index(std::uint32_t value, std::size_t count) noexcept {
    return static_cast<std::size_t>((static_cast<std::uint64_t>(value) * count) >> 15U);
}

// FUN_0044f880's 32 dword lookup, indexed by car-choice*4 + (+0x144 & 3).
constexpr std::array<std::array<std::uint8_t, 4>, 8> kChoiceBands{{
    {{0, 0, 0, 0}}, {{0, 0, 0, 1}}, {{0, 1, 1, 2}}, {{1, 2, 2, 2}},
    {{2, 2, 3, 3}}, {{3, 3, 3, 4}}, {{3, 3, 4, 4}}, {{4, 4, 4, 4}},
}};

// The 9-byte rows are FUN_0044f380(model, group, id), read from its x86
// stack lookup at VA 0x44f380..0x44f720. Groups are front, rear, and
// special/engine. Each byte is one eligibility predicate.
constexpr std::array<std::array<std::array<std::uint8_t, 9>, 3>, 8> kEligible{{
    {{{1,0,1,1,1,0,0,0,0}, {0,1,0,0,0,0,0,0,0}, {0,0,1,0,0,0,0,0,0}}},
    {{{1,0,1,1,1,0,0,0,0}, {0,1,1,0,0,0,0,0,0}, {1,0,1,0,0,0,0,0,0}}},
    {{{1,0,1,1,0,0,0,0,1}, {1,0,0,0,0,0,0,0,0}, {1,1,1,0,0,0,0,0,0}}},
    {{{1,0,1,1,1,1,0,0,1}, {1,1,1,0,1,0,0,0,0}, {1,0,1,1,0,0,0,0,0}}},
    {{{1,1,1,1,1,1,1,0,0}, {1,1,1,1,0,0,0,0,0}, {1,1,0,1,0,0,0,0,0}}},
    {{{1,1,0,1,0,1,1,1,0}, {1,0,0,1,1,0,0,0,0}, {1,1,1,1,0,0,0,0,0}}},
    {{{1,1,1,1,1,1,1,1,0}, {1,1,1,1,1,0,0,0,0}, {0,1,1,0,0,0,0,0,0}}},
    {{{1,1,1,0,1,0,0,1,1}, {1,0,0,1,1,0,0,0,0}, {0,1,0,1,0,0,0,0,0}}},
}};

constexpr std::array<std::array<std::uint32_t, 13>, 8> kVehicleResources{{
    {{266,267,268,269,270,271,272,273,274,275,276,277,278}},
    {{279,280,281,282,283,284,285,286,287,288,289,290,291}},
    {{253,254,255,256,257,258,259,260,261,262,263,264,265}},
    {{292,293,294,295,296,297,298,299,300,301,302,303,304}},
    {{305,306,307,308,309,310,311,312,313,314,315,316,317}},
    {{344,345,346,347,348,349,350,351,352,353,354,355,356}},
    {{318,319,320,321,322,323,324,325,326,327,328,329,330}},
    {{331,332,333,334,335,336,337,338,339,340,341,342,343}},
}};

constexpr std::array<std::uint32_t, 8> kCarPrices{
    9800, 10000, 15000, 20000, 27000, 40000, 52000, 64000,
};
constexpr std::array<std::uint32_t, 9> kFrontPrices{
    1200, 4000, 1100, 1000, 750, 3500, 3000, 3500, 1200,
};
constexpr std::array<std::uint32_t, 5> kRearPrices{1500, 1200, 1200, 2500, 3500};
constexpr std::array<std::uint32_t, 5> kMotorPrices{5000, 6000, 7000, 8000, 9000};
constexpr std::array<std::uint32_t, 5> kTirePrices{2500, 3000, 3500, 4000, 4500};
constexpr std::array<std::uint32_t, 5> kArmorPrices{2000, 2500, 3000, 3500, 4000};
constexpr std::array<std::uint32_t, 2> kSpecialPrices{3300, 4000};
constexpr std::array<std::array<std::uint32_t, 5>, 2> kExtraPrices{{
    {{1000,1000,1000,1000,1000}}, {{2000,2500,3000,3500,4000}},
}};
constexpr std::array<std::uint8_t, 8> kFrontSlots{1, 1, 2, 3, 3, 2, 2, 2};
constexpr std::array<std::uint32_t, 10> kModelByParityAndChoice{0,1,2,2,3,4,5,6,7,7};

[[nodiscard]] std::uint32_t front_cost(std::int32_t id, std::uint32_t level) noexcept {
    return (id >= 0 && id < static_cast<std::int32_t>(kFrontPrices.size()) && level < 5U)
        ? kFrontPrices[static_cast<std::size_t>(id)] : std::numeric_limits<std::uint32_t>::max();
}

[[nodiscard]] std::uint32_t rear_cost(std::int32_t id, std::uint32_t level) noexcept {
    return (id >= 0 && id < static_cast<std::int32_t>(kRearPrices.size()) && level < 5U)
        ? kRearPrices[static_cast<std::size_t>(id)] : std::numeric_limits<std::uint32_t>::max();
}

std::size_t execute_purchases(OriginalVersusCpuParticipant& cpu, std::int64_t& balance) noexcept {
    for (std::size_t index = 0; index < cpu.pending_purchases.size(); ++index) {
        const auto& item = cpu.pending_purchases[index];
        std::uint32_t cost = std::numeric_limits<std::uint32_t>::max();
        switch (item.kind) {
        case 1: {
            std::size_t slot = cpu.front_ids.size();
            for (std::size_t i = 0; i < cpu.front_ids.size(); ++i) {
                if (cpu.front_ids[i] == item.id) { slot = i; break; }
            }
            if (slot == cpu.front_ids.size()) {
                for (std::size_t i = 0; i < cpu.front_ids.size(); ++i) {
                    if (cpu.front_ids[i] < 0) { slot = i; break; }
                }
            }
            if (slot == cpu.front_ids.size()) break;
            const auto level = cpu.front_ids[slot] == item.id ? cpu.front_levels[slot] : 0U;
            cost = front_cost(item.id, level);
            if (balance >= cost) {
                cpu.front_ids[slot] = item.id;
                cpu.front_levels[slot] = level + 1U;
                balance -= cost;
            } else return index;
            break;
        }
        case 2: {
            if (item.id < 0 || item.id >= 5) break;
            // The candidate's third dword is its shuffle counter. FUN_0041bcc0
            // prices against the live row level, which is zero for a new rear.
            const auto level = cpu.rear_level;
            cost = rear_cost(item.id, level);
            if (balance >= cost) {
                cpu.rear_id = item.id;
                cpu.rear_level = level + 1U;
                balance -= cost;
            } else return index;
            break;
        }
        case 3:
            if (item.id == 0 || item.id == 1) {
                if (cpu.special_id >= 0) break;
                cost = kSpecialPrices[static_cast<std::size_t>(item.id)];
                if (balance >= cost) {
                    cpu.special_id = item.id;
                    balance -= cost;
                } else return index;
            } else if (item.id == 2 || item.id == 3) {
                const auto engine = static_cast<std::size_t>(item.id - 2);
                const auto level = cpu.extra_id == static_cast<std::int32_t>(engine)
                    ? cpu.extra_level : 0U;
                if (cpu.extra_id >= 0 && cpu.extra_id != static_cast<std::int32_t>(engine)) break;
                if (level >= 5U) break;
                cost = kExtraPrices[engine][level];
                if (balance >= cost) {
                    cpu.extra_id = static_cast<std::int32_t>(engine);
                    cpu.extra_level = level + 1U;
                    balance -= cost;
                } else return index;
            }
            break;
        case 4: {
            std::uint32_t* level = nullptr;
            const std::array<std::uint32_t, 5>* prices = nullptr;
            if (item.id == 0) { level = &cpu.motor; prices = &kMotorPrices; }
            else if (item.id == 1) { level = &cpu.tires; prices = &kTirePrices; }
            else if (item.id == 2) { level = &cpu.armor; prices = &kArmorPrices; }
            if (!level || *level >= 5U) break;
            cost = (*prices)[*level];
            if (balance >= cost) {
                ++*level;
                balance -= cost;
            } else return index;
            break;
        }
        default:
            break;
        }
    }
    return cpu.pending_purchases.size();
}

} // namespace

void advance_versus_cpu(OriginalVersusCpuParticipant& cpu, std::int32_t award) noexcept {
    // 0x419b33..4a adds credits as a wrapping DWORD. 0x41bdc6 and
    // the other cost comparisons are signed. 0x41bf23..68 removes
    // consumed entries and leaves the first unaffordable one in place.
    std::int64_t balance = std::bit_cast<std::int32_t>(
        static_cast<std::uint32_t>(cpu.credits) + static_cast<std::uint32_t>(award));
    const auto consumed = execute_purchases(cpu, balance);
    cpu.credits = static_cast<std::int32_t>(balance);
    cpu.pending_purchases.erase(cpu.pending_purchases.begin(),
                                cpu.pending_purchases.begin() + static_cast<std::ptrdiff_t>(consumed));
}

std::optional<OriginalVersusCpuRoster> original_versus_cpu_roster(
    const OriginalVersusCpuRosterRequest& request) {
    if (request.computer_slots.size() > 7U || request.occupied_profile_ids.size() > 8U ||
        request.profile_group > 2U ||
        request.car_choice >= kChoiceBands.size() ||
        request.initial_money > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;

    std::array<bool, 8> slots_seen{};
    for (const auto slot : request.computer_slots) {
        if (slot >= slots_seen.size() || slots_seen[slot]) return std::nullopt;
        slots_seen[slot] = true;
    }
    std::array<bool, 64> profiles_seen{};
    for (const auto id : request.occupied_profile_ids) {
        if (id >= profiles_seen.size() || profiles_seen[id]) return std::nullopt;
        profiles_seen[id] = true;
    }

    OriginalVersusCpuRoster result{};
    result.computers.reserve(request.computer_slots.size());
    result.next_profile_cursor = request.profile_group * 11U;
    Rng rng{seeded_state(request.rng_state)};

    // Selector 6 starts with eight rows, including the human row. A profile
    // attempt advances the cursor before duplicate validation, and profiles
    // are assigned in the supplied participant iteration order.
    for (const auto slot : request.computer_slots) {
        OriginalVersusCpuParticipant cpu{};
        cpu.participant_slot = slot;
        cpu.car_choice = request.car_choice;
        cpu.initial_money = request.initial_money;

        std::uint32_t profile = 64U;
        bool accepted = false;
        for (std::size_t attempts = 0; attempts < 1024U; ++attempts) {
            const auto raw = rng.draw(kProfileSite);
            profile = static_cast<std::uint32_t>(
                (static_cast<std::uint64_t>(raw.value) * 64U) / 32767U);
            if (profile >= result.next_profile_cursor)
                result.next_profile_cursor = (profile + 1U) & 63U;
            // The original indexes the 64-row profile table without a bounds
            // check. Reject 64 and retry to keep the native port memory-safe.
            const bool unique = profile < profiles_seen.size() && !profiles_seen[profile];
            cpu.profile_draws.push_back({raw.site_va, raw.state_before, raw.value,
                                         profile, raw.state_after, unique});
            if (unique) {
                profiles_seen[profile] = true;
                accepted = true;
                break;
            }
        }
        if (!accepted) return std::nullopt;
        cpu.profile_id = profile;

        const auto parameters = original_cpu_parameters(profile, CpuDifficulty::easy);
        if (!parameters) return std::nullopt;
        const auto parity = profile & 1U;
        const auto base_choice = kChoiceBands[request.car_choice][parameters->value_144 & 3U];
        cpu.car_category = base_choice;
        const auto model_for_choice = [&](std::uint32_t choice) {
            return kModelByParityAndChoice[choice * 2U + parity];
        };

        // In selector mode 6, FUN_0041b4a0 chooses the last affordable model
        // among the five parity-specific models. It retains model choice 0
        // when none pass the threshold.
        const auto percent = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(parameters->value_144) * 45U) / 32767U + 35U);
        const auto budget = static_cast<std::int64_t>(
            (static_cast<std::uint64_t>(percent) * request.initial_money) / 100U);
        auto model = model_for_choice(0U);
        for (std::uint32_t choice = 0; choice < 5U; ++choice) {
            const auto candidate_model = model_for_choice(choice);
            if (kCarPrices[candidate_model] <= static_cast<std::uint64_t>(budget))
                model = candidate_model;
        }
        cpu.model_index = model;
        cpu.paint_variant = slot;
        cpu.vehicle_resource_id = kVehicleResources[model][slot % 13U];

        cpu.credits = static_cast<std::int32_t>(request.initial_money) -
                      static_cast<std::int32_t>(kCarPrices[model]);
        std::vector<VersusPurchase> candidates;
        const auto add = [&candidates](std::uint32_t kind, std::int32_t id,
                                       std::uint32_t level = 0U) {
            candidates.push_back({kind, id, level});
        };

        // The first front item is required to be in the low-price band (1900)
        // by repeated random draws. Later front slots accept any eligible item.
        std::vector<std::int32_t> front_options;
        for (std::int32_t id = 0; id < 9; ++id)
            if (kEligible[model][0][static_cast<std::size_t>(id)]) front_options.push_back(id);
        for (std::uint32_t front_slot = 0; front_slot < kFrontSlots[model]; ++front_slot) {
            if (front_options.empty()) return std::nullopt;
            std::size_t selected = 0;
            bool found = false;
            for (std::size_t attempts = 0; attempts < 1024U; ++attempts) {
                auto draw = rng.draw(kFrontSite);
                cpu.purchase_draws.push_back(draw);
                selected = random_index(draw.value, front_options.size());
                if (front_slot != 0U || front_cost(front_options[selected], 0U) <= 1900U) {
                    found = true;
                    break;
                }
            }
            if (!found) return std::nullopt;
            add(1U, front_options[selected]);
            front_options.erase(front_options.begin() + static_cast<std::ptrdiff_t>(selected));
        }

        std::vector<std::int32_t> rear_options;
        for (std::int32_t id = 0; id < 5; ++id)
            if (kEligible[model][1][static_cast<std::size_t>(id)]) rear_options.push_back(id);
        if (!rear_options.empty()) {
            const auto draw = rng.draw(kRearSite);
            cpu.purchase_draws.push_back(draw);
            const auto id = rear_options[random_index(draw.value, rear_options.size())];
            add(2U, id, (id == 1 || id == 2) ? 3U : 0U);
        }

        // Fresh CPU rows have an empty 4-bit special/extra mask. Specials
        // start at candidate level 4 (one use); engine upgrades start at 0.
        for (std::int32_t id = 0; id < 4; ++id) {
            if (kEligible[model][2][static_cast<std::size_t>(id)])
                add(3U, id, id < 2 ? 4U : 0U);
        }
        add(4U, 0, 0); // motor
        add(4U, 1, 0); // tires
        add(4U, 2, 0); // armor

        // Expand each candidate into its five potential levels. The first
        // type-1 candidate is inserted deterministically; later entries use
        // the original per-row uniform selection at VA 0x41bb62.
        auto& queue = cpu.pending_purchases;
        queue.reserve(candidates.size() * 5U);
        std::vector<bool> active(candidates.size(), true);
        std::size_t active_count = candidates.size();
        bool first = true;
        while (active_count) {
            std::size_t selected = 0;
            if (first) {
                auto it = std::find_if(candidates.begin(), candidates.end(),
                    [](const VersusPurchase& c) { return c.kind == 1U; });
                if (it != candidates.end()) selected = static_cast<std::size_t>(it - candidates.begin());
                first = false;
            } else {
                const auto draw = rng.draw(kShuffleSite);
                cpu.purchase_draws.push_back(draw);
                const auto ordinal = random_index(draw.value, active_count);
                std::size_t seen = 0;
                for (; selected < active.size(); ++selected) {
                    if (active[selected] && seen++ == ordinal) break;
                }
                if (selected >= active.size()) return std::nullopt;
            }
            queue.push_back(candidates[selected]);
            ++candidates[selected].level;
            if (candidates[selected].level >= 5U) {
                active[selected] = false;
                --active_count;
            }
        }

        // FUN_0041b4a0 moves the first tire-upgrade candidate into one of the
        // first five queue positions when it was randomized beyond position 4.
        auto tire = std::find_if(queue.begin(), queue.end(), [](const VersusPurchase& c) {
            return c.kind == 4U && c.id == 1;
        });
        if (tire != queue.end() && static_cast<std::size_t>(tire - queue.begin()) >= 5U) {
            const auto draw = rng.draw(kTireSwapSite);
            cpu.purchase_draws.push_back(draw);
            std::iter_swap(tire, queue.begin() + static_cast<std::ptrdiff_t>(
                random_index(draw.value, 5U)));
        }

        advance_versus_cpu(cpu, 0);
        result.computers.push_back(std::move(cpu));
    }
    result.final_rng_state = rng.state;
    return result;
}

} // namespace mcr::simulation

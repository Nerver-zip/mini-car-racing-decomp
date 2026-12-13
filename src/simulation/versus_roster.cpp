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
#include <utility>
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

[[nodiscard]] bool is_supported_setup_mode(OriginalCpuSetupMode mode) noexcept {
    return mode == OriginalCpuSetupMode::championship_restore_preload ||
           mode == OriginalCpuSetupMode::championship_single_player ||
           mode == OriginalCpuSetupMode::championship_local_multiplayer ||
           mode == OriginalCpuSetupMode::versus;
}

[[nodiscard]] bool randomize_purchase_queue(OriginalVersusCpuParticipant& cpu,
                                            std::vector<VersusPurchase> candidates,
                                            bool no_installed_front,
                                            Rng& rng) {
    std::erase_if(candidates, [](const VersusPurchase& candidate) {
        return candidate.level >= 5U;
    });

    auto& queue = cpu.pending_purchases;
    queue.clear();
    queue.reserve(candidates.size() * 5U);
    std::vector<bool> active(candidates.size(), true);
    std::size_t active_count = candidates.size();
    bool first = no_installed_front;
    while (active_count) {
        std::size_t selected = 0;
        if (first) {
            const auto it = std::find_if(candidates.begin(), candidates.end(),
                [](const VersusPurchase& candidate) { return candidate.kind == 1U; });
            if (it != candidates.end())
                selected = static_cast<std::size_t>(it - candidates.begin());
            first = false;
        } else {
            const auto draw = rng.draw(kShuffleSite);
            cpu.purchase_draws.push_back(draw);
            const auto ordinal = random_index(draw.value, active_count);
            std::size_t seen = 0;
            for (; selected < active.size(); ++selected) {
                if (active[selected] && seen++ == ordinal) break;
            }
            if (selected >= active.size()) return false;
        }

        queue.push_back(candidates[selected]);
        ++candidates[selected].level;
        if (candidates[selected].level >= 5U) {
            active[selected] = false;
            --active_count;
        }
    }

    // 0x41bc17..0x41bc4e skips the tire search if the installed
    // front count at [esp+0x38] is nonzero. EDI then remains 3.
    if (!no_installed_front) return true;

    // FUN_0041b4a0 moves the first tire-upgrade candidate into one of the
    // first five queue positions when it was randomized beyond position 4.
    const auto tire = std::find_if(queue.begin(), queue.end(), [](const VersusPurchase& candidate) {
        return candidate.kind == 4U && candidate.id == 1;
    });
    if (tire != queue.end() && static_cast<std::size_t>(tire - queue.begin()) >= 5U) {
        const auto draw = rng.draw(kTireSwapSite);
        cpu.purchase_draws.push_back(draw);
        std::iter_swap(tire, queue.begin() + static_cast<std::ptrdiff_t>(
            random_index(draw.value, 5U)));
    }
    return true;
}

[[nodiscard]] std::optional<OriginalVersusCpuParticipant> construct_cpu_participant(
    OriginalCpuSetupMode mode, std::uint32_t slot, std::uint32_t profile,
    std::uint32_t car_choice, std::uint32_t paint_variant,
    std::uint32_t initial_money, Rng& rng) {
    if (!is_supported_setup_mode(mode) || slot >= 8U || profile >= 64U ||
        car_choice >= kChoiceBands.size() || paint_variant >= 13U ||
        initial_money > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return std::nullopt;

    OriginalVersusCpuParticipant cpu{};
    cpu.participant_slot = slot;
    cpu.profile_id = profile;
    cpu.car_choice = car_choice;
    cpu.paint_variant = paint_variant;
    cpu.initial_money = initial_money;

    const auto parameters = original_cpu_parameters(profile, CpuDifficulty::easy);
    if (!parameters) return std::nullopt;
    const auto parity = profile & 1U;
    const auto base_choice = kChoiceBands[car_choice][parameters->value_144 & 3U];
    cpu.car_category = base_choice;
    const auto model_for_choice = [&](std::uint32_t choice) {
        return kModelByParityAndChoice[choice * 2U + parity];
    };

    // FUN_0041b4a0 selects constants by the coordinator mode. Selectors 1/5
    // use 35 and 60; Versus selector 6 uses 45 and 35. The exact signed
    // x86 multiply/divide sequences yield these floors for 15-bit words.
    std::uint32_t model = model_for_choice(base_choice);
    if (mode != OriginalCpuSetupMode::championship_restore_preload) {
        const auto multiplier = mode == OriginalCpuSetupMode::versus ? 45U : 35U;
        const auto addend = mode == OriginalCpuSetupMode::versus ? 35U : 60U;
        const auto percent = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(parameters->value_144) * multiplier) / 32767U + addend);
        // 0x41b572 uses only the low dword before signed division by 100.
        const auto threshold = std::bit_cast<std::int32_t>(percent * initial_money) / 100;

        // The first profile/parity model remains the default. The routine tests
        // five candidates and retains the last whose price fits the threshold.
        model = model_for_choice(0U);
        for (std::uint32_t choice = 0; choice < 5U; ++choice) {
            const auto candidate_model = model_for_choice(choice);
            if (static_cast<std::int32_t>(kCarPrices[candidate_model]) <= threshold)
                model = candidate_model;
        }
    }
    cpu.model_index = model;
    cpu.vehicle_resource_id = kVehicleResources[model][paint_variant];
    cpu.credits = static_cast<std::int32_t>(initial_money);
    if (mode != OriginalCpuSetupMode::championship_restore_preload)
        cpu.credits -= static_cast<std::int32_t>(kCarPrices[model]);

    // Fresh and restored participants enter the same 0x41b4a0 queue
    // builder after the optional model selection and price deduction.
    auto setup = original_cpu_rebuild_purchase_queue(std::move(cpu), rng.state);
    if (!setup) return std::nullopt;
    rng.state = setup->final_rng_state;
    cpu = std::move(setup->participant);
    if (mode == OriginalCpuSetupMode::versus) advance_versus_cpu(cpu, 0);
    return cpu;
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
        auto row = construct_cpu_participant(OriginalCpuSetupMode::versus, slot, profile,
                                             request.car_choice, slot, request.initial_money, rng);
        if (!row) return std::nullopt;
        row->profile_draws = std::move(cpu.profile_draws);
        result.computers.push_back(std::move(*row));
    }
    result.final_rng_state = rng.state;
    return result;
}

std::optional<OriginalCpuParticipantConstruction> original_cpu_participant(
    const OriginalCpuParticipantRequest& request) {
    Rng rng{request.rng_state};
    auto row = construct_cpu_participant(request.mode, request.participant_slot,
                                         request.profile_id, request.car_choice,
                                         request.paint_variant, request.initial_money, rng);
    if (!row) return std::nullopt;
    return OriginalCpuParticipantConstruction{std::move(*row), rng.state};
}

std::optional<OriginalCpuQueueReconstruction> original_cpu_rebuild_purchase_queue(
    OriginalVersusCpuParticipant cpu, std::uint32_t rng_state) {
    if (cpu.participant_slot >= 8U || cpu.profile_id >= 64U || cpu.model_index >= 8U ||
        cpu.paint_variant >= 13U || cpu.credits < 0 || cpu.rear_id < -1 || cpu.rear_id >= 5 ||
        cpu.rear_level > 5U || cpu.extra_id < -1 || cpu.extra_id >= 2 || cpu.extra_level > 5U ||
        cpu.special_id < -1 || cpu.special_id >= 2 || cpu.motor > 5U || cpu.tires > 5U ||
        cpu.armor > 5U)
        return std::nullopt;
    for (std::size_t i = 0; i < cpu.front_ids.size(); ++i)
        if (cpu.front_ids[i] < -1 || cpu.front_ids[i] >= 9 || cpu.front_levels[i] > 5U)
            return std::nullopt;

    const auto model = static_cast<std::size_t>(cpu.model_index);
    Rng rng{rng_state};
    cpu.pending_purchases.clear();
    cpu.purchase_draws.clear();

    std::vector<std::int32_t> front_options;
    for (std::int32_t id = 0; id < 9; ++id)
        if (kEligible[model][0][static_cast<std::size_t>(id)]) front_options.push_back(id);
    const bool has_installed_front = std::any_of(cpu.front_ids.begin(), cpu.front_ids.begin() + kFrontSlots[model],
        [](std::int32_t id) { return id >= 0; });
    std::vector<VersusPurchase> candidates;
    const auto add = [&candidates](std::uint32_t kind, std::int32_t id, std::uint32_t level) {
        if (level < 5U) candidates.push_back({kind, id, level});
    };

    if (!has_installed_front) {
        // With no installed front, FUN_0041b4a0 uses its fresh-car path:
        // choose the first front repeatedly until it costs at most 1900,
        // then select the remaining front slots without that restriction.
        for (std::uint32_t front_slot = 0; front_slot < kFrontSlots[model]; ++front_slot) {
            if (front_options.empty()) return std::nullopt;
            std::size_t selected = 0;
            bool accepted = false;
            for (std::size_t attempts = 0; attempts < 1024U; ++attempts) {
                const auto draw = rng.draw(kFrontSite);
                cpu.purchase_draws.push_back(draw);
                selected = random_index(draw.value, front_options.size());
                if (front_slot != 0U || front_cost(front_options[selected], 0U) <= 1900U) {
                    accepted = true;
                    break;
                }
            }
            if (!accepted) return std::nullopt;
            add(1U, front_options[selected], 0U);
            front_options.erase(front_options.begin() + static_cast<std::ptrdiff_t>(selected));
        }
    } else {
        // Existing front IDs are removed from the candidate pool even when
        // their installed level has reached the cap. Empty slots are filled
        // from the remaining eligible IDs at VA 0x41b797.
        for (const auto id : cpu.front_ids) {
            if (id < 0) continue;
            const auto it = std::find(front_options.begin(), front_options.end(), id);
            if (it != front_options.end()) front_options.erase(it);
        }
        for (std::size_t front_slot = 0; front_slot < kFrontSlots[model]; ++front_slot) {
            auto id = cpu.front_ids[front_slot];
            auto level = cpu.front_levels[front_slot];
            if (id < 0) {
                if (front_options.empty()) return std::nullopt;
                const auto draw = rng.draw(kFrontSite);
                cpu.purchase_draws.push_back(draw);
                const auto selected = random_index(draw.value, front_options.size());
                id = front_options[selected];
                level = 0U;
                front_options.erase(front_options.begin() + static_cast<std::ptrdiff_t>(selected));
            }
            add(1U, id, level);
        }
    }

    // 0x41b909..937 still selects from a one-element pool for an
    // installed item below level five. The candidate level is then set
    // by ID at 0x41b9b3..9ca, independently of the installed level.
    std::vector<std::int32_t> rear_options;
    if (cpu.rear_id < 0) {
        for (std::int32_t id = 0; id < 5; ++id)
            if (kEligible[model][1][static_cast<std::size_t>(id)]) rear_options.push_back(id);
    } else if (cpu.rear_level < 5U) {
        rear_options.push_back(cpu.rear_id);
    }
    if (!rear_options.empty()) {
        const auto draw = rng.draw(kRearSite);
        cpu.purchase_draws.push_back(draw);
        const auto id = rear_options[random_index(draw.value, rear_options.size())];
        add(2U, id, (id == 1 || id == 2) ? 3U : 0U);
    }

    // The 4-bit mask starts with all special/engine choices. Installed
    // special and extra values remove the corresponding choices at
    // 0x41b9d9..a27; the model eligibility lookup gates each remaining ID.
    std::uint32_t special_mask = 0x0fU;
    if (cpu.special_id == 0 || cpu.special_id == 1) special_mask &= 0x0cU;
    if (cpu.extra_id == 0) special_mask &= ~0x08U;
    if (cpu.extra_id == 1) special_mask &= ~0x04U;
    for (std::int32_t id = 0; id < 4; ++id) {
        if (!kEligible[model][2][static_cast<std::size_t>(id)] ||
            (special_mask & (1U << static_cast<std::uint32_t>(id))) == 0U)
            continue;
        add(3U, id, id < 2 ? 4U : cpu.extra_level);
    }
    add(4U, 0, cpu.motor);
    add(4U, 1, cpu.tires);
    add(4U, 2, cpu.armor);

    if (!randomize_purchase_queue(cpu, std::move(candidates), !has_installed_front, rng))
        return std::nullopt;
    return OriginalCpuQueueReconstruction{std::move(cpu), rng.state};
}

std::optional<std::uint32_t> original_cpu_vehicle_resource_id(
    std::uint32_t model_index, std::uint32_t paint_variant) noexcept {
    if (model_index >= kVehicleResources.size() || paint_variant >= 13U)
        return std::nullopt;
    return kVehicleResources[model_index][paint_variant];
}

std::optional<OriginalChampionshipCpuRoster> original_championship_cpu_roster(
    const OriginalChampionshipCpuRosterRequest& request) {
    if (request.mode == OriginalCpuSetupMode::versus || !is_supported_setup_mode(request.mode) ||
        request.profile_group > 2U || request.computer_slots.size() > 7 ||
        (!request.participant_paints.empty() && request.participant_paints.size() != 8))
        return std::nullopt;
    OriginalChampionshipCpuRoster result{};
    auto& paints = result.participant_paints;
    paints.fill(-1);
    std::copy(request.participant_paints.begin(), request.participant_paints.end(), paints.begin());
    for (const auto paint : paints)
        if (paint < -1 || paint > 12) return std::nullopt;
    // 0x4191eb..0x419226 scans the whole roster before assigning each paint.
    for (auto& paint : paints) {
        if (paint != -1) continue;
        int next = 1;
        while (std::find(paints.begin(), paints.end(), next) != paints.end()) ++next;
        paint = next;
    }
    result.next_profile_cursor = request.profile_group * 11U;
    Rng rng{seeded_state(request.rng_seed)};
    std::array<bool, 8> seen{};
    for (auto slot : request.computer_slots) {
        if (slot >= paints.size() || seen[slot]) return std::nullopt;
        seen[slot] = true;
        auto cpu = construct_cpu_participant(request.mode, slot, result.next_profile_cursor++,
            request.car_choice, static_cast<std::uint32_t>(paints[slot]), request.initial_money, rng);
        if (!cpu) return std::nullopt;
        result.computers.push_back(std::move(*cpu));
    }
    result.final_rng_state = rng.state;
    return result;
}

} // namespace mcr::simulation

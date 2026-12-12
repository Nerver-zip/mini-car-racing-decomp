// Controlled FUN_0040f630 trials. Standard input declares only the initial
// object kinds and subsequent allocation requests, never expected slots.
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_object_buckets.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace mcr::simulation;

int main() {
    unsigned n, requests;
    while (std::cin >> n >> requests) {
        if (n > FunRearObjectPool::capacity || requests == 0 || requests > 32) return 2;
        FunObjectClock clock;
        std::uint32_t rng{};
        for (unsigned i = 0; i < n + requests; ++i) {
            unsigned kind;
            if (!(std::cin >> kind) || kind > 12) return 2;
            const auto x = static_cast<float>(static_cast<int>(i % 7) - 3);
            const auto handle = clock.allocate({static_cast<std::uint16_t>(kind), x, static_cast<float>(i),
                                                0.F, 0x40000000});
            if (i < n) continue;
            if (handle) (void)next_fun_cosmetic_random(rng);
            std::cout << i << ' ' << kind << ' ' << (handle ? static_cast<int>(handle->slot) : -1)
                      << ' ' << (handle && handle->evicted) << ' ' << rng << ' ' << clock.pool.active_count() << '\n';
            struct Entry { int bucket; std::uint64_t order; std::size_t slot; };
            std::vector<Entry> entries;
            for (std::size_t j = 0; j < clock.pool.capacity; ++j) {
                if (clock.pool.is_active(j))
                    entries.push_back({fun_object_bucket_index(clock.pool.at(j).x, 32.F),
                                       clock.generations[j], j});
            }
            std::stable_sort(entries.begin(), entries.end(), fun_object_precedes<Entry>);
            for (const auto& entry : entries) {
                const auto& obj = clock.pool.at(entry.slot);
                std::cout << entry.bucket << ' ' << entry.slot << ' ' << obj.kind << ' ' << obj.timer
                          << ' ' << obj.x << ' ' << obj.y << ' ' << obj.z << '\n';
            }
        }
    }
    return std::cin.eof() && std::cout ? 0 : 2;
}

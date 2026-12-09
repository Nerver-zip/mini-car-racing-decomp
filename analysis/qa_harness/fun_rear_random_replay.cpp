// Replay two prepared oil or glue placements against a caller-supplied RNG state.
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include <cstdint>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    using namespace mcr::simulation;
    if (argc != 3) return 2;
    const auto kind = std::strtol(argv[1], nullptr, 0);
    if (kind != 1 && kind != 2) return 2;
    std::uint32_t rng = static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 0));
    FunRearMineWorld world(15.0F, &rng);
    OriginalVehicleState car{};
    FunRefillState equipment{};
    equipment.rear_remaining = 2;
    for (int tick = 504; tick <= 516; ++tick) {
        if (tick == 504 || tick == 516) {
            const auto result = world.deploy(car, equipment, 0, static_cast<int>(kind), true);
            if (!result.mine_created) return 1;
            std::printf("%d,%u,%u\n", tick,
                        static_cast<unsigned>(world.mines().back().animation_frame), rng);
        }
        FunRearMineWorld::Update update{};
        world.contact_pass({}, update);
    }
}

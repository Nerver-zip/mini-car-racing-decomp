// Animation-only replay of the standard mine in the prepared r58 capture.
// The owner is omitted from contact testing so the mine remains active; the
// comparison checks only the object's frame and countdown bytes.
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include <cstdio>
int main() {
    using namespace mcr::simulation;
    FunRearMineWorld world; OriginalVehicleState car{}; FunRefillState eq{};
    eq.rear_remaining = 1;
    (void)world.deploy(car, eq, 0, 0, true);
    for (int tick = 504; tick <= 609; ++tick) {
        FunRearMineWorld::Update update{}; world.contact_pass({}, update);
        if (world.mines().empty()) return 1;
        std::printf("%d,%u,%u\n", tick, static_cast<unsigned>(world.mines()[0].animation_frame),
                    static_cast<unsigned>(world.mines()[0].animation_countdown));
    }
}

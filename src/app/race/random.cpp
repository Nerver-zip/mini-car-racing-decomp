#include "random.hpp"

namespace mcr::app::race {

simulation::FunGameplayRng &process_fun_gameplay_rng() {
    static simulation::FunGameplayRng rng;
    return rng;
}

simulation::FunCosmeticRng &process_fun_cosmetic_rng() {
    static simulation::FunCosmeticRng rng;
    return rng;
}

} // namespace mcr::app::race

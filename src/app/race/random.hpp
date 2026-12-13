#pragma once

#include "mcr/simulation/fun_cosmetic_rng.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"

namespace mcr::app::race {

// Each stream spans race restarts and menu visits. Access the two
// process-lifetime generators separately to preserve the draw order.
simulation::FunGameplayRng &process_fun_gameplay_rng();
simulation::FunCosmeticRng &process_fun_cosmetic_rng();

} // namespace mcr::app::race

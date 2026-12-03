#include "mcr/simulation/fun_mode_score.hpp"

#include <cstdlib>
#include <iostream>

using namespace mcr::simulation;

namespace {
int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; ++failures; } } while (false)

void deathmatch() {
    FunModeScore score(FunMode::deathmatch, 2);
    CHECK(score.score(0) == 0 && score.score(1) == 0);
    score.credited_elimination(0, 0);
    CHECK(score.score(0) == 0);
    score.credited_elimination(0, 1);
    score.credited_elimination(0, 1);
    CHECK(score.score(0) == 2 && score.score(1) == 0);
    score.flagged_destruction_penalty(0);
    score.flagged_destruction_penalty(0);
    score.flagged_destruction_penalty(0);
    CHECK(score.score(0) == 0);
    score.flag_acquired(1);
    CHECK(!score.carrier() && score.score(1) == 0);
}

void capture() {
    FunModeScore score(FunMode::capture_flag, 2);
    score.flag_captured(0);
    CHECK(score.score(0) == 0);
    score.flag_acquired(0);
    score.flag_captured(1);
    CHECK(score.carrier() == 0 && score.score(1) == 0);
    score.flag_captured(0);
    CHECK(score.score(0) == 1 && !score.carrier());
    score.flag_captured(0);
    CHECK(score.score(0) == 1);
    score.flag_acquired(1);
    score.flag_lost();
    score.flag_captured(1);
    CHECK(score.score(1) == 0);
    score.reset();
    CHECK(score.score(0) == 0 && !score.carrier());
}

void keep() {
    FunModeScore score(FunMode::keep_flag, 2);
    score.flag_acquired(0);
    CHECK(score.carrier() == 0 && score.score(0) == 1);
    for (int i = 0; i < 240; ++i) score.carrier_update();
    CHECK(score.score(0) == 1);
    score.carrier_update();
    CHECK(score.score(0) == 2);
    score.flag_lost();
    for (int i = 0; i < 300; ++i) score.carrier_update();
    CHECK(score.score(0) == 2);
    score.flag_acquired(1);
    CHECK(score.score(1) == 1);
    score.flag_captured(1);
    CHECK(score.score(1) == 1 && score.carrier() == 1);
    score.reset();
    CHECK(score.score(0) == 0 && score.score(1) == 0 && !score.carrier());
}
}  // namespace

int main() {
    deathmatch();
    capture();
    keep();
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

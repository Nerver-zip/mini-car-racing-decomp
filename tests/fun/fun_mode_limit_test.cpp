#include "mcr/simulation/fun_mode_limit.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

using namespace mcr::simulation;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };
    const std::array<int, 2> zero{0, 0};
    FunModeLimit timed({FunMode::deathmatch, FunLimitKind::minutes, 1});
    check(timed.duration_ticks() == 7200 && timed.score_limit() == 0, "timed setup");
    for (int i = 0; i < 500; ++i) timed.update(true, zero);
    check(timed.remaining_ticks() == 7200 && !timed.finished(), "countdown does not consume time");
    for (int i = 0; i < 7200; ++i) timed.update(false, zero);
    check(timed.remaining_ticks() == 0 && !timed.finished(), "zero is not yet negative");
    timed.update(false, zero);
    check(timed.remaining_ticks() == -1 && timed.finished(), "negative ends zero-score tie");
    timed.update(false, zero);
    check(timed.remaining_ticks() == -1, "finished state latches");
    timed.reset();
    check(timed.remaining_ticks() == 7200 && !timed.finished(), "timer reset");

    FunModeLimit score({FunMode::capture_flag, FunLimitKind::score, 10});
    check(score.score_limit() == 10 && score.duration_ticks() == 0, "score setup");
    const std::array<int, 2> above{11, 0};
    score.update(false, above);
    check(!score.finished(), "original equality does not match above limit");
    const std::array<int, 2> exact{0, 10};
    score.update(false, exact);
    check(score.finished(), "exact score finishes");
    score.reset();
    check(!score.finished(), "score reset");

    FunModeLimit keep({FunMode::keep_flag, FunLimitKind::score, 10});
    check(keep.score_limit() == 100, "keep multiplies score by ten");
    const std::array<int, 1> ten{10};
    keep.update(false, ten);
    check(!keep.finished(), "keep does not finish at unscaled limit");
    const std::array<int, 1> hundred{100};
    keep.update(false, hundred);
    check(keep.finished(), "keep finishes at scaled limit");

    FunModeLimit max_time({FunMode::keep_flag, FunLimitKind::minutes, 100});
    check(max_time.duration_ticks() == 720000 && max_time.score_limit() == 0,
          "maximum selected minutes and disabled score");
    for (int invalid : {0, 101}) {
        bool rejected = false;
        try { (void)FunModeLimit({FunMode::deathmatch, FunLimitKind::score, invalid}); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "out-of-range selected limit rejected");
    }
    return failures == 0 ? 0 : 1;
}

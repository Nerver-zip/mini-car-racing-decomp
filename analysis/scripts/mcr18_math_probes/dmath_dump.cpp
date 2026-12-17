#include "mcr/simulation/deterministic_math.hpp"  // build with -Iinclude src/simulation/deterministic_math.cpp
#include <cmath>
#include <cstdio>
#include <random>
namespace d = mcr::simulation::dmath;
int main() {
  std::mt19937_64 rng(777);
  auto uni = [&](double lo, double hi) { return lo + (hi - lo) * (double)(rng() >> 11) * 0x1p-53; };
  for (int i = 0; i < 60000; ++i) {
    double x = uni(-8, 8), y = uni(-8, 8), z = uni(-1.5, 1.5);
    float xf = (float)x, yf = (float)y;
    auto sl = d::round_to_extended(d::sin_dd({x, 0})), cl = d::round_to_extended(d::cos_dd({x, 0}));
    std::printf("%a %a %a %a %a %a %a %a %a %a %a %a %a %a %a %a %a\n", x, y, z,
      d::sin(x), d::cos(x), d::tan(z), d::atan(x), d::atan2(y, x), d::hypot(x, y),
      d::pow(std::fabs(x) * 0.5, 1.1), (double)d::sin(xf), (double)d::cos(xf), (double)d::atan(xf), (double)d::atan2(yf, xf),
      sl.hi, sl.lo, cl.hi);
    std::printf("L %a\n", cl.lo);
  }
}

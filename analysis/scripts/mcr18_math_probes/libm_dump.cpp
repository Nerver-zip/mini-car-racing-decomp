#include <cmath>
#include <cstdio>
#include <random>
int main() {
  std::mt19937_64 rng(777);
  auto uni = [&](double lo, double hi) { return lo + (hi - lo) * (double)(rng() >> 11) * 0x1p-53; };
  for (int i = 0; i < 60000; ++i) {
    double x = uni(-8, 8), y = uni(-8, 8), z = uni(-1.5, 1.5);
    float xf = (float)x, yf = (float)y; long double xl = x;
    long double sl = std::sin(xl), cl = std::cos(xl);
    std::printf("%a %a %a %a %a %a %a %a %a %a %a %a %a %a %a %a %a\n", x, y, z,
      std::sin(x), std::cos(x), std::tan(z), std::atan(x), std::atan2(y, x), std::hypot(x, y),
      std::pow(std::fabs(x) * 0.5, 1.1), (double)std::sin(xf), (double)std::cos(xf), (double)std::atan(xf), (double)std::atan2(yf, xf),
      (double)sl, (double)(sl - (long double)(double)sl), (double)cl + 0.0 * (double)(cl - (long double)(double)cl));
    std::printf("L %a\n", (double)(cl - (long double)(double)cl));
  }
}

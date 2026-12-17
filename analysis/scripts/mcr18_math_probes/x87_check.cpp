#include "mcr/simulation/deterministic_math.hpp"  // build with -Iinclude src/simulation/deterministic_math.cpp
#include <cstdio>
#include <cstring>
#include <cmath>
#include <random>
namespace d = mcr::simulation::dmath;
static long double fsin(long double x){ long double r; asm("fsin":"=t"(r):"0"(x)); return r; }
static long double fcos(long double x){ long double r; asm("fcos":"=t"(r):"0"(x)); return r; }
static long double fptan(long double x){ long double r, one; asm("fptan":"=t"(one),"=u"(r):"0"(x)); return r; }
static long double fpatan(long double y, long double x){ long double r; asm("fpatan":"=t"(r):"0"(x),"u"(y):"st(1)"); return r; }
static bool same(long double a, long double b){ return std::memcmp(&a,&b,10)==0; }
int main() {
  std::mt19937_64 rng(5);
  int bad[4]{}, badexact[4]{}; long n = 0;
  for (int i = 0; i < 400000; ++i) {
    long double x = (long double)((double)(rng() >> 11) * 0x1p-53 - 0.5) * 20.0L;
    // add extended-only bits
    x += (long double)((double)(rng() >> 40)) * 0x1p-80L;
    long double y = (long double)((double)(rng() >> 11) * 0x1p-53 - 0.5) * 20.0L + (long double)(rng() >> 50) * 0x1p-75L;
    ++n;
    if (!same(d::sin(x), fsin(x))) ++bad[0];
    if (!same(d::cos(x), fcos(x))) ++bad[1];
    if (std::fabs((double)x) < 1.5 && !same(d::tan(x), fptan(x))) ++bad[2];
    if (!same(d::atan2(y, x), fpatan(y, x))) ++bad[3];
  }
  std::printf("n=%ld sin=%d cos=%d tan=%d atan2=%d\n", n, bad[0], bad[1], bad[2], bad[3]);
}

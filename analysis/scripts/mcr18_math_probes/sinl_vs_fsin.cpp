#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
static long double fsin(long double x){ long double r; asm("fsin":"=t"(r):"0"(x)); return r; }
static long double fcos(long double x){ long double r; asm("fcos":"=t"(r):"0"(x)); return r; }
static long double fpatan(long double y, long double x){ long double r; asm("fpatan":"=t"(r):"0"(x),"u"(y):"st(1)"); return r; }
static bool same(long double a, long double b){ return std::memcmp(&a,&b,10)==0; }
int main() {
  std::mt19937_64 rng(5); int b[5]{};
  for (int i = 0; i < 200000; ++i) {
    long double x = (long double)((double)(rng() >> 11) * 0x1p-53 - 0.5) * 20.0L + (long double)(rng() >> 40) * 0x1p-80L;
    long double y = (long double)((double)(rng() >> 11) * 0x1p-53 - 0.5) * 20.0L;
    double xd = (double)x;
    b[0] += !same(std::sin(x), fsin(x)); b[1] += !same(std::cos(x), fcos(x)); b[2] += !same(std::atan2(y, x), fpatan(y, x));
    b[3] += std::sin(xd) != (double)fsin(xd); b[4] += std::cos(xd) != (double)fcos(xd);
  }
  std::printf("sinl!=fsin %d cosl!=fcos %d atan2l!=fpatan %d sin!=(double)fsin %d cos!=(double)fcos %d of 200000\n", b[0], b[1], b[2], b[3], b[4]);
}

// Evaluate each libm function the simulation calls on a fixed pseudo-random
// input set and print one FNV digest plus the first inputs per function.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
template <class T> std::uint64_t bits(T v) { std::uint64_t b = 0; std::memcpy(&b, &v, sizeof(T) > 8 ? 10 : sizeof(T)); return b; }
struct Acc { const char* name; std::uint64_t h = 1469598103934665603ULL; unsigned long n = 0;
  template <class T> void add(T v) { auto b = bits(v); for (int i = 0; i < 8; ++i) { h ^= (b >> (8*i)) & 255; h *= 1099511628211ULL; } ++n; } };
int main(int argc, char** argv) {
  const bool dump = argc > 1;
  std::mt19937_64 rng(12345);
  auto uni = [&](double lo, double hi) { return lo + (hi - lo) * (double)(rng() >> 11) * 0x1p-53; };
  Acc s{"sin"}, c{"cos"}, t{"tan"}, a{"atan"}, a2{"atan2"}, hy{"hypot"}, pw{"pow"}, rm{"remainder"},
      sf{"sinf"}, cf{"cosf"}, af{"atanf"}, a2f{"atan2f"}, sl{"sinl"}, cl{"cosl"}, a2l{"atan2l"};
  const int N = 2000000;
  for (int i = 0; i < N; ++i) {
    double x = uni(-8, 8), y = uni(-8, 8), z = uni(-1.5, 1.5);
    auto chk = [&](Acc& acc, auto v, double in) { acc.add(v); if (dump && i < 3) std::printf("%s %a -> %a\n", acc.name, in, (double)v); };
    chk(s, std::sin(x), x); chk(c, std::cos(x), x); chk(t, std::tan(z), z); chk(a, std::atan(x), x);
    chk(a2, std::atan2(y, x), y); chk(hy, std::hypot(x, y), x); chk(pw, std::pow(std::fabs(x) * 0.5, 1.1), x);
    chk(rm, std::remainder(x * 40.0, 2.0 * 3.141592653589793), x);
    float xf = (float)x, yf = (float)y;
    chk(sf, std::sin(xf), x); chk(cf, std::cos(xf), x); chk(af, std::atan(xf), x); chk(a2f, std::atan2(yf, xf), x);
    long double xl = x;
    s.n += 0; chk(sl, std::sin(xl), x); chk(cl, std::cos(xl), x); chk(a2l, std::atan2((long double)y, xl), x);
  }
  for (Acc* acc : {&s,&c,&t,&a,&a2,&hy,&pw,&rm,&sf,&cf,&af,&a2f,&sl,&cl,&a2l}) std::printf("%-10s %016llx\n", acc->name, (unsigned long long)acc->h);
}

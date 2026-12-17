#include <cstdio>
#include <cstring>
#include <cstdint>
#include <random>
static long double fsin(long double x){ long double r; asm("fsin":"=t"(r):"0"(x)); return r; }
static long double fcos(long double x){ long double r; asm("fcos":"=t"(r):"0"(x)); return r; }
static void hex(long double v){ unsigned char b[10]; std::memcpy(b,&v,10); uint64_t m; std::memcpy(&m,b,8); unsigned e = b[8] | (b[9]<<8); std::printf(" %04x:%016llx", e, (unsigned long long)m); }
int main() {
  std::mt19937_64 rng(11);
  for (int i = 0; i < 20000; ++i) {
    long double x = (long double)((double)(rng() >> 11) * 0x1p-53 - 0.5) * 20.0L + (long double)(rng() >> 40) * 0x1p-80L;
    hex(x); hex(fsin(x)); hex(fcos(x)); std::printf("\n");
  }
}

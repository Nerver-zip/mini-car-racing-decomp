#include <cstdio>
#include <thread>
#include <cstdint>
static unsigned cw() { std::uint16_t v; __asm__ volatile("fnstcw %0" : "=m"(v)); return v; }
static unsigned mx() { unsigned v; __asm__ volatile("stmxcsr %0" : "=m"(v)); return v; }
int main() {
    volatile long double third = 1.0L / 3.0L;
    std::printf("main cw=%#x mxcsr=%#x 1/3 mant bits test=%d\n", cw(), mx(), (double)(third*3.0L - 1.0L) != 0);
    std::thread t([] { std::printf("thread cw=%#x mxcsr=%#x\n", cw(), mx()); });
    t.join();
}

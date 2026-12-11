// Nitro flame emitter record check: runs the portable port (fun_nitro_flame_emitter.hpp) on
// participant-0 car blocks dumped by the shim (FUN_NITRO_CAR_TRACE, fun_nitro_car.bin) and prints
// one line per record: tick nozzle sample x y z (float bits) frame layer. Driven by nitro_flame_verify.py.
// Scratch driver: run the Nitro flame port on original car blocks (fun_nitro_car.bin rows).
#include "mcr/simulation/fun_nitro_flame_emitter.hpp"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <cinttypes>
#include <cstdlib>

static float ff(const unsigned char* p) { float f; std::memcpy(&f, p, 4); return f; }
static double dd(const unsigned char* p) { double d; std::memcpy(&d, p, 8); return d; }
static std::uint32_t uu(const unsigned char* p) { std::uint32_t u; std::memcpy(&u, p, 4); return u; }

int main(int argc, char** argv) {
    FILE* fp = std::fopen(argv[1], "rb");
    if (!fp) return 2;
    std::vector<unsigned char> data;
    unsigned char buf[65536]; size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, fp)) > 0) data.insert(data.end(), buf, buf + n);
    std::fclose(fp);
    std::size_t off = 0;
    while (off + 12 <= data.size()) {
        const std::uint32_t tick = uu(&data[off]), rng = uu(&data[off + 4]), size = uu(&data[off + 8]);
        const unsigned char* car = &data[off + 12];
        off += 12 + size;
        bool want = false;
        for (int a = 2; a < argc; ++a) if (std::strtoul(argv[a], nullptr, 10) == tick) want = true;
        if (!want) continue;
        mcr::simulation::FunNitroFlameInputs in;
        for (int i = 0; i < 3; ++i) for (int c = 0; c < 4; ++c) in.matrix[i][c] = ff(car + 0x56c + 16 * i + 4 * c);
        for (int a = 0; a < 3; ++a) in.position[a] = dd(car + 0x6f8 + 8 * a);
        for (int a = 0; a < 3; ++a) in.nozzle_base[a] = ff(car + 0x5f8 + 4 * a);
        in.nozzle_lateral = {ff(car + 0x7d8), ff(car + 0x7d4)};
        std::int32_t boost; std::memcpy(&boost, car + 0x874, 4);
        in.booster_timer = boost;
        in.car_active = car[0x795] != 0;
        std::int32_t count; std::memcpy(&count, car + 0x308, 4);
        in.count = count;
        in.layer = car[0x7b8];
        std::uint32_t state = rng;
        auto next = [&state]() -> std::uint32_t {
            state = state * 214013U + 2531011U;
            return (state >> 16U) & 0x7fffU;
        };
        const auto recs = mcr::simulation::original_nitro_flame_records(in, next);
        for (const auto& r : recs) {
            std::uint32_t bx, by, bz;
            std::memcpy(&bx, &r.position[0], 4); std::memcpy(&by, &r.position[1], 4); std::memcpy(&bz, &r.position[2], 4);
            std::printf("%" PRIu32 " %u %u %08x %08x %08x %u %u\n", tick, r.nozzle, r.sample, bx, by, bz, r.frame, r.layer);
        }
        std::printf("# tick %" PRIu32 " records %zu draws_end %08x\n", tick, recs.size(), state);
    }
    return 0;
}

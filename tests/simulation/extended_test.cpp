// SoftExtended against the x87 unit, and on every target against a digest of
// the same operations. A race shared with an ARM64 computer depends on it.
#include "mcr/simulation/extended.hpp"
#include "mcr/simulation/float_environment.hpp"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

namespace {
using mcr::simulation::SoftExtended;

int failures = 0;

std::uint64_t random_bits() {
    static std::uint64_t state = 0x9E3779B97F4A7C15ULL;
    state ^= state << 13U;
    state ^= state >> 7U;
    state ^= state << 17U;
    return state;
}

// Doubles whose sums cancel, tie and lose bits: close exponents and many
// significands with few set bits.
double sample() {
    const auto bits = random_bits();
    auto fraction = random_bits() >> 12U;
    if (bits & 1U)
        fraction &= ~((std::uint64_t{1} << (bits >> 1U) % 52U) - 1U);
    const auto range = (bits & 0x100U) ? 8U : 120U;
    const auto exponent = 1023U - range / 2U + (bits >> 16U) % range;
    return std::bit_cast<double>((bits & (std::uint64_t{1} << 63U)) |
                                 (std::uint64_t{exponent} << 52U) | fraction);
}

std::uint64_t digest = 14695981039346656037ULL;
void add(std::uint64_t bits) {
    for (int i = 0; i < 8; ++i) {
        digest ^= (bits >> (8 * i)) & 0xffU;
        digest *= 1099511628211ULL;
    }
}

struct Parts {
    double high, low;
    bool operator==(const Parts &other) const {
        const auto bits = [](double v) {
            return v != v ? ~std::uint64_t{0} : std::bit_cast<std::uint64_t>(v);
        };
        return bits(high) == bits(other.high) && bits(low) == bits(other.low);
    }
};
template <typename T> Parts parts(T value) {
    const double high = static_cast<double>(value);
    return {high, static_cast<double>(value - static_cast<T>(high))};
}

template <typename T> struct Chain {
    T a, b, c;
    Chain(double x, double y, double z)
        : a(T(x) * T(y) + T(z)), b(T(x) / T(y)), c(T(z) * T(x) - T(y)) {}
};

#if defined(__LDBL_MANT_DIG__) && __LDBL_MANT_DIG__ == 64
#define COMPARE_NATIVE 1
#else
#define COMPARE_NATIVE 0
#endif

void check(const char *what, SoftExtended soft, [[maybe_unused]] long double native) {
    const auto got = parts(soft);
    add(std::bit_cast<std::uint64_t>(got.high));
    add(std::bit_cast<std::uint64_t>(got.low));
    add(std::bit_cast<std::uint32_t>(static_cast<float>(soft)));
#if COMPARE_NATIVE
    const auto want = parts(native);
    const float f = static_cast<float>(soft), g = static_cast<float>(native);
    if (got == want && ((f != f && g != g) ||
                        std::bit_cast<std::uint32_t>(f) == std::bit_cast<std::uint32_t>(g)))
        return;
    if (++failures < 20)
        std::fprintf(stderr, "%s: %a %a, x87 %a %a\n", what, got.high, got.low, want.high,
                     want.low);
#else
    (void)what;
#endif
}

void random_operations() {
    for (int i = 0; i < 400000; ++i) {
        const double x = sample(), y = sample(), z = sample();
        const Chain<SoftExtended> s(x, y, z);
        const Chain<long double> n(x, y, z);
        check("x*y+z", s.a, n.a);
        check("x/y", s.b, n.b);
        check("a+b", s.a + s.b, n.a + n.b);
        check("a-c", s.a - s.c, n.a - n.c);
        check("a*c", s.a * s.c, n.a * n.c);
        check("c/a", s.c / s.a, n.c / n.a);
        const bool negative = s.a < SoftExtended{0};
        check("root", square_root(negative ? -s.a : s.a),
              __builtin_sqrtl(negative ? -n.a : n.a));
        check("truncated", truncated(s.b), __builtin_truncl(n.b));
        check("absolute", absolute(s.c), __builtin_fabsl(n.c));
#if COMPARE_NATIVE
        if ((s.a < s.b) != (n.a < n.b) || (s.a >= s.c) != (n.a >= n.c) || (s.a == s.b) != (n.a == n.b)) {
            ++failures;
            std::fprintf(stderr, "comparison\n");
        }
        if (n.b < 0x1p62L && n.b > -0x1p62L &&
            static_cast<std::int64_t>(s.b) != static_cast<std::int64_t>(n.b)) {
            ++failures;
            std::fprintf(stderr, "integer conversion\n");
        }
#endif
    }
}

void special_values() {
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double tiny = std::numeric_limits<double>::denorm_min();
    constexpr double values[]{0.0, -0.0, 1.0, -1.0, 0.1, inf, -inf, nan, tiny, 3 * tiny,
                              0x1p-1022, 0x1.fffffffffffffp1023, 0x1p-149, 0x1.8p-149,
                              0x1.fffffep127, 0x1.ffffffp127, 32767.0};
    for (const double x : values) {
        check("value", SoftExtended{x}, x);
        for (const double y : values) {
            check("sum", SoftExtended{x} + SoftExtended{y}, static_cast<long double>(x) + y);
            check("difference", SoftExtended{x} - SoftExtended{y}, static_cast<long double>(x) - y);
            check("product", SoftExtended{x} * SoftExtended{y}, static_cast<long double>(x) * y);
            check("quotient", SoftExtended{x} / SoftExtended{y}, static_cast<long double>(x) / y);
            const auto sx = SoftExtended{x}, sy = SoftExtended{y};
            if ((sx < sy) != (x < y) || (sx == sy) != (x == y) || (sx >= sy) != (x >= y)) {
                ++failures;
                std::fprintf(stderr, "comparison of %a and %a\n", x, y);
            }
        }
    }
    for (const auto integer : {std::numeric_limits<std::int64_t>::min(), std::int64_t{-7},
                               std::int64_t{0}, std::numeric_limits<std::int64_t>::max()}) {
        check("integer", SoftExtended{integer}, static_cast<long double>(integer));
        if (static_cast<std::int64_t>(SoftExtended{integer}) != integer) {
            ++failures;
            std::fprintf(stderr, "integer round trip\n");
        }
    }
}
} // namespace

int main() {
    const mcr::simulation::SimulationFloatEnvironment environment;
    random_operations();
    special_values();
    constexpr std::uint64_t expected = 0x4981f9f42edd4b09ULL;
    std::printf("extended digest %016llx\n", static_cast<unsigned long long>(digest));
    if (digest != expected) {
        std::fprintf(stderr, "digest differs from %016llx\n",
                     static_cast<unsigned long long>(expected));
        ++failures;
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#include "mcr/simulation/deterministic_math.hpp"

#include "mcr/simulation/float_environment.hpp"

#include <bit>
#include <cstdint>
#include <initializer_list>
#include <limits>

#if MCR_NATIVE_EXTENDED && (defined(__GNUC__) || defined(__clang__)) &&                            \
    (defined(__i386__) || defined(__x86_64__))
#define MCR_DMATH_X87 1
#else
#define MCR_DMATH_X87 0
#endif

// Exact-product and error-free transformations below rely on every
// operation being rounded separately. Never contract a*b+c into an FMA.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif
// Double-double arithmetic needs every double operation rounded to
// binary64 (SSE2 on x86-64, NEON on ARM64), not to x87 extended.
#if defined(__FLT_EVAL_METHOD__) && __FLT_EVAL_METHOD__ != 0
#error "deterministic math requires FLT_EVAL_METHOD == 0"
#endif

namespace mcr::simulation::dmath {
namespace {

struct TripleDouble {
    double a, b, c;
};

#include "dmath_constants.inc"

constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double quiet_nan = std::numeric_limits<double>::quiet_NaN();

// --- Exact helpers without the C library ---------------------------------

constexpr bool is_nan(double x) noexcept { return x != x; }
constexpr bool is_inf(double x) noexcept { return x == infinity || x == -infinity; }
constexpr double fabs_(double x) noexcept {
    return std::bit_cast<double>(std::bit_cast<std::uint64_t>(x) & ~(std::uint64_t{1} << 63));
}
constexpr bool sign_bit(double x) noexcept { return std::bit_cast<std::uint64_t>(x) >> 63; }
constexpr double copysign_(double magnitude, double sign) noexcept {
    return sign_bit(sign) ? -fabs_(magnitude) : fabs_(magnitude);
}
// 2^e for -1022 <= e <= 1023.
constexpr double pow2(int e) noexcept {
    return std::bit_cast<double>(static_cast<std::uint64_t>(e + 1023) << 52);
}
// Exact scaling by 2^e in steps that stay normal for the values used here.
double scale(double x, int e) noexcept {
    while (e > 1000) {
        x *= pow2(1000);
        e -= 1000;
    }
    while (e < -1000) {
        x *= pow2(-1000);
        e += 1000;
    }
    return x * pow2(e);
}
// Unbiased exponent of a finite non-zero normal or subnormal double.
int exponent(double x) noexcept {
    const auto bits = std::bit_cast<std::uint64_t>(x);
    const int biased = static_cast<int>((bits >> 52) & 0x7FF);
    if (biased)
        return biased - 1023;
    return exponent(x * pow2(54)) - 54;
}
bool power_of_two(double x) noexcept {
    return (std::bit_cast<std::uint64_t>(x) & ((std::uint64_t{1} << 52) - 1)) == 0 &&
           ((std::bit_cast<std::uint64_t>(x) >> 52) & 0x7FF) != 0;
}
// Round to the nearest integer, ties to even, |x| < 2^52.
double round_even(double x) noexcept {
    constexpr double magic = 0x1p52;
    if (fabs_(x) >= magic)
        return x;
    const double y = fabs_(x);
    const double r = (y + magic) - magic;
    return copysign_(r, x);
}

// --- Double-double arithmetic --------------------------------------------

DoubleDouble two_sum(double a, double b) noexcept {
    const double s = a + b;
    const double bb = s - a;
    const double e = (a - (s - bb)) + (b - bb);
    return {s, e};
}
DoubleDouble quick_two_sum(double a, double b) noexcept {
    const double s = a + b;
    const double e = b - (s - a);
    return {s, e};
}
// Dekker's split (no FMA). Inputs here stay far below 2^996.
DoubleDouble split(double a) noexcept {
    const double c = 134217729.0 * a;
    const double hi = c - (c - a);
    return {hi, a - hi};
}
DoubleDouble two_prod(double a, double b) noexcept {
    const double p = a * b;
    const auto [ah, al] = split(a);
    const auto [bh, bl] = split(b);
    const double e = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
    return {p, e};
}
DoubleDouble add(DoubleDouble a, DoubleDouble b) noexcept {
    auto s = two_sum(a.hi, b.hi);
    const auto t = two_sum(a.lo, b.lo);
    s.lo += t.hi;
    s = quick_two_sum(s.hi, s.lo);
    s.lo += t.lo;
    return quick_two_sum(s.hi, s.lo);
}
DoubleDouble neg(DoubleDouble a) noexcept { return {-a.hi, -a.lo}; }
DoubleDouble sub(DoubleDouble a, DoubleDouble b) noexcept { return add(a, neg(b)); }
DoubleDouble add(DoubleDouble a, double b) noexcept { return add(a, DoubleDouble{b, 0.0}); }
DoubleDouble mul(DoubleDouble a, DoubleDouble b) noexcept {
    auto p = two_prod(a.hi, b.hi);
    p.lo += a.hi * b.lo + a.lo * b.hi;
    return quick_two_sum(p.hi, p.lo);
}
DoubleDouble mul(DoubleDouble a, double b) noexcept {
    auto p = two_prod(a.hi, b);
    p.lo += a.lo * b;
    return quick_two_sum(p.hi, p.lo);
}
DoubleDouble div(DoubleDouble a, DoubleDouble b) noexcept {
    const double q1 = a.hi / b.hi;
    auto r = sub(a, mul(b, q1));
    const double q2 = r.hi / b.hi;
    r = sub(r, mul(b, q2));
    const double q3 = r.hi / b.hi;
    return add(quick_two_sum(q1, q2), q3);
}
DoubleDouble sqrt_dd(DoubleDouble a) noexcept {
    if (a.hi <= 0.0)
        return {a.hi == 0.0 ? a.hi : quiet_nan, 0.0};
    const double x = __builtin_sqrt(a.hi);  // correctly rounded (IEEE)
    const auto e = sub(a, two_prod(x, x));
    return quick_two_sum(x, e.hi / (2.0 * x));
}
DoubleDouble scale(DoubleDouble a, int e) noexcept { return {scale(a.hi, e), scale(a.lo, e)}; }

// --- Trigonometric functions ----------------------------------------------

// sin(r)/r and cos(r) for |r| <~ 0.8: Taylor terms beyond index 9 are below
// 2^-63 and evaluated in double; the leading ones in double-double.
DoubleDouble sin_kernel(DoubleDouble r) noexcept {
    const auto z = mul(r, r);
    double tail = 0.0;
    for (int i = 14; i >= 9; --i) {
        const double c = (i % 2 ? -1.0 : 1.0) * inverse_factorial[2 * i + 1].hi;
        tail = tail * z.hi + c;
    }
    DoubleDouble acc{tail, 0.0};
    for (int i = 8; i >= 0; --i) {
        const auto f = inverse_factorial[2 * i + 1];
        acc = add(mul(acc, z), i % 2 ? neg(f) : f);
    }
    return mul(acc, r);
}
DoubleDouble cos_kernel(DoubleDouble r) noexcept {
    const auto z = mul(r, r);
    double tail = 0.0;
    for (int i = 14; i >= 9; --i) {
        const double c = (i % 2 ? -1.0 : 1.0) * inverse_factorial[2 * i].hi;
        tail = tail * z.hi + c;
    }
    DoubleDouble acc{tail, 0.0};
    for (int i = 8; i >= 0; --i) {
        const auto f = inverse_factorial[2 * i];
        acc = add(mul(acc, z), i % 2 ? neg(f) : f);
    }
    return acc;
}

// The 66-bit pi/2 of the x87 FSIN/FCOS/FPTAN reduction (MCR-16 evidence:
// analysis/evidence/MCR-16-NETWORK.md, last bit of the heading).
constexpr TripleDouble x87_pi_over_2{0x1.921fb54442d18p0, 0x1.1a6p-54, 0.0};

struct Reduced {
    DoubleDouble r;
    int quadrant;  // k mod 4
};

// x - k*C with C = c.a + c.b + c.c. Sterbenz makes x.hi - k*c.a exact for
// k >= 1; the remaining terms are small when the result is small, so the
// relative accuracy holds near multiples of pi/2.
Reduced reduce(DoubleDouble x, const TripleDouble &c) noexcept {
    if (fabs_(x.hi) <= 0x1.921fb54442d18p-1)
        return {x, 0};
    if (fabs_(x.hi) > 0x1p28) {
        // Outside the simulation's range: fold exactly (fmod is exact in
        // IEEE-754, so every library agrees) by the binary64 2*pi. The
        // result is deterministic and finite but not accurate.
        x = two_sum(__builtin_fmod(x.hi, 0x1.921fb54442d18p+2), x.lo);
    }
    const double k = round_even(x.hi * (1.0 / 0x1.921fb54442d18p+0));
    const auto p1 = two_prod(k, c.a);
    const auto p2 = two_prod(k, c.b);
    const double p3 = k * c.c;
    auto r = two_sum(x.hi - p1.hi, x.lo);
    r = add(r, -p1.lo);
    r = sub(r, p2);
    r = add(r, -p3);
    // k mod 4 for any integral double k.
    double m = k - 4.0 * round_even(k * 0.25);  // in {-2,...,2}
    if (m < 0)
        m += 4.0;
    return {r, static_cast<int>(m) & 3};
}

DoubleDouble sin_reduced(const Reduced &v) noexcept {
    switch (v.quadrant) {
    case 1:
        return cos_kernel(v.r);
    case 2:
        return neg(sin_kernel(v.r));
    case 3:
        return neg(cos_kernel(v.r));
    default:
        return sin_kernel(v.r);
    }
}
DoubleDouble cos_reduced(const Reduced &v) noexcept {
    switch (v.quadrant) {
    case 1:
        return neg(sin_kernel(v.r));
    case 2:
        return neg(cos_kernel(v.r));
    case 3:
        return sin_kernel(v.r);
    default:
        return cos_kernel(v.r);
    }
}
DoubleDouble tan_reduced(const Reduced &v) noexcept {
    const auto s = sin_kernel(v.r);
    const auto c = cos_kernel(v.r);
    return v.quadrant & 1 ? neg(div(c, s)) : div(s, c);
}

bool finite(DoubleDouble x) noexcept { return !is_nan(x.hi) && !is_inf(x.hi); }

// --- Inverse tangent --------------------------------------------------------

// atan(u) for |u| <= 1/16 + tiny.
DoubleDouble atan_kernel(DoubleDouble u) noexcept {
    const auto z = mul(u, u);
    double tail = 0.0;
    for (int i = 14; i >= 7; --i)
        tail = tail * z.hi + (i % 2 ? -1.0 : 1.0) * inverse_odd[i].hi;
    DoubleDouble acc{tail, 0.0};
    for (int i = 6; i >= 0; --i)
        acc = add(mul(acc, z), i % 2 ? neg(inverse_odd[i]) : inverse_odd[i]);
    return mul(acc, u);
}

// atan(t) for 0 <= t <= 1.
DoubleDouble atan_unit(DoubleDouble t) noexcept {
    const double k = round_even(t.hi * 8.0);
    const double c = k * 0.125;
    const auto numerator = add(t, -c);
    const auto denominator = add(mul(t, c), 1.0);
    const auto u = div(numerator, denominator);
    return add(atan_eighths[static_cast<int>(k)], atan_kernel(u));
}

// --- Logarithm and exponential (pow) ---------------------------------------

DoubleDouble log_dd(double x) noexcept {
    int e = exponent(x);
    double m = scale(x, -e);  // [1, 2)
    if (m > 0x1.6a09e667f3bcdp+0) {  // sqrt(2)
        m *= 0.5;
        ++e;
    }
    // log(m) = 2 atanh(s), s = (m - 1) / (m + 1), |s| <= 0.1716.
    const auto s = div(DoubleDouble{m - 1.0, 0.0}, two_sum(m, 1.0));
    const auto z = mul(s, s);
    double tail = 0.0;
    for (int i = 22; i >= 10; --i)
        tail = tail * z.hi + inverse_odd[i].hi;
    DoubleDouble acc{tail, 0.0};
    for (int i = 9; i >= 0; --i)
        acc = add(mul(acc, z), inverse_odd[i]);
    const auto log_m = mul(mul(acc, s), 2.0);
    return add(mul(ln2_dd, static_cast<double>(e)), log_m);
}

DoubleDouble exp_dd(DoubleDouble z) noexcept {
    if (z.hi > 709.0)
        return {infinity, 0.0};
    if (z.hi < -745.0)
        return {0.0, 0.0};
    const double k = round_even(z.hi * inv_ln2_dd.hi);
    auto r = sub(z, mul(ln2_dd, k));
    r = scale(r, -6);  // |r| <= 0.0055
    DoubleDouble acc = inverse_factorial[12];
    for (int i = 11; i >= 0; --i)
        acc = add(mul(acc, r), inverse_factorial[i]);
    for (int i = 0; i < 6; ++i)
        acc = mul(acc, acc);
    return scale(acc, static_cast<int>(k));
}

// --- Rounding ---------------------------------------------------------------

float float_from_bits(std::uint32_t b) noexcept { return std::bit_cast<float>(b); }

} // namespace

DoubleDouble sin_dd(DoubleDouble x) noexcept {
    if (!finite(x))
        return {quiet_nan, 0.0};
    if (x.hi == 0.0)
        return x;
    return sin_reduced(reduce(x, pi_over_2_3));
}
DoubleDouble cos_dd(DoubleDouble x) noexcept {
    if (!finite(x))
        return {quiet_nan, 0.0};
    return cos_reduced(reduce(x, pi_over_2_3));
}
DoubleDouble tan_dd(DoubleDouble x) noexcept {
    if (!finite(x))
        return {quiet_nan, 0.0};
    if (x.hi == 0.0)
        return x;
    return tan_reduced(reduce(x, pi_over_2_3));
}
DoubleDouble sin_x87_dd(DoubleDouble x) noexcept {
    if (!finite(x))
        return {quiet_nan, 0.0};
    if (x.hi == 0.0 || fabs_(x.hi) >= 0x1p63)  // FSIN leaves ST(0) unchanged
        return x;
    return sin_reduced(reduce(x, x87_pi_over_2));
}
DoubleDouble cos_x87_dd(DoubleDouble x) noexcept {
    if (!finite(x))
        return {quiet_nan, 0.0};
    if (fabs_(x.hi) >= 0x1p63)
        return x;
    return cos_reduced(reduce(x, x87_pi_over_2));
}
DoubleDouble tan_x87_dd(DoubleDouble x) noexcept {
    if (!finite(x))
        return {quiet_nan, 0.0};
    if (x.hi == 0.0 || fabs_(x.hi) >= 0x1p63)
        return x;
    return tan_reduced(reduce(x, x87_pi_over_2));
}

DoubleDouble atan_dd(DoubleDouble x) noexcept {
    if (is_nan(x.hi))
        return x;
    if (x.hi == 0.0)
        return x;
    const bool negative = x.hi < 0.0;
    const DoubleDouble a = negative ? neg(x) : x;
    DoubleDouble result;
    if (is_inf(a.hi))
        result = pi_over_2_dd;
    else if (a.hi > 1.0 || (a.hi == 1.0 && a.lo > 0.0))
        result = sub(pi_over_2_dd, atan_unit(div(DoubleDouble{1.0, 0.0}, a)));
    else
        result = atan_unit(a);
    return negative ? neg(result) : result;
}

DoubleDouble atan2_dd(DoubleDouble y, DoubleDouble x) noexcept {
    if (is_nan(y.hi) || is_nan(x.hi))
        return {quiet_nan, 0.0};
    const bool y_negative = sign_bit(y.hi);
    const bool x_negative = sign_bit(x.hi);
    DoubleDouble angle;
    if (y.hi == 0.0) {
        angle = x_negative ? pi_dd : DoubleDouble{0.0, 0.0};
    } else if (x.hi == 0.0) {
        angle = pi_over_2_dd;
    } else if (is_inf(x.hi) && is_inf(y.hi)) {
        angle = x_negative ? three_pi_over_4_dd : pi_over_4_dd;
    } else if (is_inf(x.hi)) {
        angle = x_negative ? pi_dd : DoubleDouble{0.0, 0.0};
    } else if (is_inf(y.hi)) {
        angle = pi_over_2_dd;
    } else {
        const DoubleDouble ay = y_negative ? neg(y) : y;
        const DoubleDouble ax = x_negative ? neg(x) : x;
        if (ay.hi < ax.hi || (ay.hi == ax.hi && ay.lo <= ax.lo))
            angle = atan_unit(div(ay, ax));
        else
            angle = sub(pi_over_2_dd, atan_unit(div(ax, ay)));
        if (x_negative)
            angle = sub(pi_dd, angle);
    }
    if (y_negative)
        angle = neg(angle);
    // atan2(-0, +x) is -0.
    if (angle.hi == 0.0)
        angle.hi = copysign_(0.0, y.hi);
    return angle;
}

DoubleDouble hypot_dd(double x, double y) noexcept {
    if (is_inf(x) || is_inf(y))
        return {infinity, 0.0};
    if (is_nan(x) || is_nan(y))
        return {quiet_nan, 0.0};
    double ax = fabs_(x), ay = fabs_(y);
    if (ax < ay) {
        const double t = ax;
        ax = ay;
        ay = t;
    }
    if (ax == 0.0)
        return {0.0, 0.0};
    int e = 0;
    if (ax > 0x1p500) {
        e = 600;
    } else if (ax < 0x1p-500) {
        e = -600;
    }
    ax = scale(ax, -e);
    ay = scale(ay, -e);
    const auto sum = add(two_prod(ax, ax), two_prod(ay, ay));
    return scale(sqrt_dd(sum), e);
}

DoubleDouble pow_dd(double x, double y) noexcept {
    if (x == 1.0 || y == 0.0)
        return {1.0, 0.0};
    if (!(x > 0.0) || is_inf(x) || is_nan(y) || is_inf(y))
        return {quiet_nan, 0.0};
    return exp_dd(mul(log_dd(x), y));
}

double round_to_double(DoubleDouble v) noexcept { return v.lo == 0.0 ? v.hi : v.hi + v.lo; }

float round_to_float(DoubleDouble v) noexcept {
    if (v.lo == 0.0)
        return static_cast<float>(v.hi);  // keeps the sign of zero
    const double h = v.hi + v.lo;  // normalized: equals hi except on a tie
    const float f = static_cast<float>(h);
    if (is_nan(h) || is_inf(h) || static_cast<double>(f) == h || v.lo == 0.0)
        return f;
    // h lies strictly between two floats a < h < b; decide on the midpoint.
    const auto bits = std::bit_cast<std::uint32_t>(f);
    const bool below = static_cast<double>(f) < h;  // f is the lower neighbour
    const bool positive = !(bits >> 31);
    // Neighbour on the other side of h, by integer adjacency of floats.
    const float other = float_from_bits(below == positive ? bits + 1 : bits - 1);
    const double lower = below ? static_cast<double>(f) : static_cast<double>(other);
    const double upper = below ? static_cast<double>(other) : static_cast<double>(f);
    const double midpoint = lower + (upper - lower) * 0.5;  // exact (25 bits)
    if (h < midpoint)
        return static_cast<float>(lower);
    if (h > midpoint)
        return static_cast<float>(upper);
    if (v.lo > 0.0 && v.hi == h)
        return static_cast<float>(upper);
    if (v.lo < 0.0 && v.hi == h)
        return static_cast<float>(lower);
    return f;
}

DoubleDouble round_to_extended(DoubleDouble v) noexcept {
    if (v.hi == 0.0 || is_nan(v.hi) || is_inf(v.hi) || v.lo == 0.0)
        return {v.hi, 0.0};  // +0 low part
    int e = exponent(v.hi);
    if (power_of_two(v.hi) && (v.lo < 0.0) != (v.hi < 0.0))
        --e;  // the value lies in the binade below |hi|
    if (e - 63 < -1074)
        return {v.hi + v.lo, 0.0};  // subnormal range: binary64 suffices
    const double quantum = scale(1.0, e - 63);
    const double rounded = round_even(v.lo / quantum) * quantum;
    auto result = quick_two_sum(v.hi, rounded);
    if (result.lo == 0.0)
        result.lo = 0.0;  // one representation of zero for digests
    return result;
}

Extended to_extended(DoubleDouble v) noexcept {
    const auto e = round_to_extended(v);
    // Exact at 64-bit x87 precision; the guard pins it.
    if (e.lo == 0.0)
        return static_cast<Extended>(e.hi);  // keeps the sign of zero
    const SimulationFloatEnvironment environment;
    return static_cast<Extended>(e.hi) + static_cast<Extended>(e.lo);
}

DoubleDouble from_extended(Extended v) noexcept {
    const SimulationFloatEnvironment environment;
    const double hi = static_cast<double>(v);
    if (is_nan(hi) || is_inf(hi))
        return {hi, 0.0};
    return {hi, static_cast<double>(v - static_cast<Extended>(hi))};
}

float sin(float x) noexcept { return round_to_float(sin_dd({x, 0.0})); }
double sin(double x) noexcept { return round_to_double(sin_dd({x, 0.0})); }
float cos(float x) noexcept { return round_to_float(cos_dd({x, 0.0})); }
double cos(double x) noexcept { return round_to_double(cos_dd({x, 0.0})); }
namespace {
// The scope is per thread: a race owns the thread that steps it.
thread_local bool portable_trigonometry = !MCR_DMATH_X87;

#if MCR_DMATH_X87
// The x87 instructions themselves, as the original executes them. Their
// last bit is not correctly rounded (MCR-18 evidence), and captures of
// the original resolve binary64 ties with it.
bool x87_in_range(long double x) noexcept {
    const long double limit = 0x1p63L;
    return x < limit && x > -limit;
}
long double out_of_range(long double x) noexcept {
    return x != x || x == x + x ? std::numeric_limits<long double>::quiet_NaN() : x;
}
long double fsin(long double x) noexcept {
    if (!x87_in_range(x))
        return out_of_range(x);
    const SimulationFloatEnvironment environment;
    long double r;
    __asm__("fsin" : "=t"(r) : "0"(x));
    return r;
}
long double fcos(long double x) noexcept {
    if (!x87_in_range(x))
        return out_of_range(x);
    const SimulationFloatEnvironment environment;
    long double r;
    __asm__("fcos" : "=t"(r) : "0"(x));
    return r;
}
long double fptan(long double x) noexcept {
    if (!x87_in_range(x))
        return out_of_range(x);
    const SimulationFloatEnvironment environment;
    long double r;
    __asm__("fptan\n\tfstp %%st(0)" : "=t"(r) : "0"(x));
    return r;
}
long double fpatan(long double y, long double x) noexcept {
    const SimulationFloatEnvironment environment;
    long double r;
    __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)");
    return r;
}
#endif
} // namespace

PortableTrigonometry::PortableTrigonometry() noexcept : previous_(portable_trigonometry) {
    portable_trigonometry = true;
}
PortableTrigonometry::~PortableTrigonometry() { portable_trigonometry = previous_; }

Extended sin(Extended x) noexcept {
#if MCR_DMATH_X87
    if (!portable_trigonometry)
        return fsin(x);
#endif
    return to_extended(sin_x87_dd(from_extended(x)));
}
Extended cos(Extended x) noexcept {
#if MCR_DMATH_X87
    if (!portable_trigonometry)
        return fcos(x);
#endif
    return to_extended(cos_x87_dd(from_extended(x)));
}
Extended tan(Extended x) noexcept {
#if MCR_DMATH_X87
    if (!portable_trigonometry)
        return fptan(x);
#endif
    return to_extended(tan_x87_dd(from_extended(x)));
}
Extended atan(Extended x) noexcept {
#if MCR_DMATH_X87
    if (!portable_trigonometry)
        return fpatan(x, 1.0L);
#endif
    return to_extended(atan_dd(from_extended(x)));
}
Extended atan2(Extended y, Extended x) noexcept {
#if MCR_DMATH_X87
    if (!portable_trigonometry)
        return fpatan(y, x);
#endif
    return to_extended(atan2_dd(from_extended(y), from_extended(x)));
}
float tan(float x) noexcept { return round_to_float(tan_dd({x, 0.0})); }
double tan(double x) noexcept { return round_to_double(tan_dd({x, 0.0})); }
float atan(float x) noexcept { return round_to_float(atan_dd({x, 0.0})); }
double atan(double x) noexcept { return round_to_double(atan_dd({x, 0.0})); }
float atan2(float y, float x) noexcept { return round_to_float(atan2_dd({y, 0.0}, {x, 0.0})); }
double atan2(double y, double x) noexcept { return round_to_double(atan2_dd({y, 0.0}, {x, 0.0})); }
float hypot(float x, float y) noexcept { return round_to_float(hypot_dd(x, y)); }
double hypot(double x, double y) noexcept { return round_to_double(hypot_dd(x, y)); }
double pow(double x, double y) noexcept {
    if (x == 0.0 && y > 0.0)
        return 0.0;
    return round_to_double(pow_dd(x, y));
}

std::uint64_t self_test_digest() noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    const auto add_bits = [&](std::uint64_t bits) {
        for (int i = 0; i < 8; ++i) {
            h ^= (bits >> (8 * i)) & 0xFF;
            h *= 1099511628211ULL;
        }
    };
    const auto add_double = [&](double d) { add_bits(std::bit_cast<std::uint64_t>(d)); };
    const auto add_dd = [&](DoubleDouble d) {
        const auto e = round_to_extended(d);
        add_double(e.hi);
        add_double(e.lo);
    };
    // A fixed spread of headings, slopes and ratios, including values near
    // quadrant boundaries and the MCR-16 slide heading.
    std::uint64_t state = 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < 256; ++i) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const double u = static_cast<double>(state >> 11) * 0x1p-53;  // [0, 1)
        const double x = (u - 0.5) * 16.0;
        const double y = (static_cast<double>((state >> 7) & 0xFFFF) - 32768.0) / 4096.0;
        add_double(sin(x));
        add_double(cos(x));
        add_double(atan2(y, x));
        add_double(hypot(x, y));
        add_double(atan(x));
        add_double(tan(x * 0.09));
        add_double(static_cast<double>(sin(static_cast<float>(x))));
        add_double(static_cast<double>(atan2(static_cast<float>(y), static_cast<float>(x))));
        add_dd(sin_x87_dd({x, 0.0}));
        add_dd(cos_x87_dd({x, 0.0}));
        add_double(pow(fabs_(x) * 0.5 + 0.25, 1.1));
    }
    add_dd(cos_x87_dd({0x1.128f08c1eca5cp+1, 0.0}));
    add_double(cos(0x1.921fb54442d18p0));
    return h;
}

std::uint64_t arithmetic_fingerprint() noexcept {
    std::uint64_t h = self_test_digest();
    const auto add_bits = [&](std::uint64_t bits) {
        for (int i = 0; i < 8; ++i) {
            h ^= (bits >> (8 * i)) & 0xFF;
            h *= 1099511628211ULL;
        }
    };
    const auto add_double = [&](double d) { add_bits(std::bit_cast<std::uint64_t>(d)); };
    const SimulationFloatEnvironment environment;
    const PortableTrigonometry shared;
    // Mirrors the simulation's mixed-precision patterns: extended chains
    // stored to double and float, float products widened, and division.
    // volatile keeps the compiler from folding them at build time.
    // Plain variables hide the Extended operands behind these stores.
    volatile double a_hi = 0x1.6a09e667f3bccp+0;
    volatile double a_lo = 0x1.21p-53;
    Extended a = static_cast<Extended>(a_hi) + a_lo;
    volatile double b = 0x1.3c0ca428c59fbp-3;
    volatile float c = 0x1.99999ap-4F;
    for (int i = 0; i < 64; ++i) {
        const Extended x = a * b - static_cast<Extended>(c) / 3.0;
        const Extended y = x * x + a / (b + 1.0);
        add_double(static_cast<double>(x));
        add_double(static_cast<double>(static_cast<float>(y)));
        const auto parts = from_extended(y);
        add_double(parts.hi);
        add_double(parts.lo);
        a = y - static_cast<Extended>(static_cast<double>(y)) + 1.25 + x * 0.5;
        // Bounded chaotic sequences: no infinities, whose NaNs carry a sign
        // that depends on the target.
        b = b * (1.0 - b) * 3.9;
        c = static_cast<float>(c * (1.0F - c) * 3.7F);
        add_double(static_cast<double>(c));
        add_double(b);
    }
    // The Extended transcendentals of a shared race over headings, slopes
    // and the MCR-16 slide yaw, whose FCOS last bit decides a binary64 tie.
    std::uint64_t state = 0xD1B54A32D192ED03ULL;
    for (int i = 0; i < 512; ++i) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const Extended x =
            (static_cast<Extended>(state >> 11) * 0x1p-53 - 0.5) * 13.0;
        for (const Extended v : {sin(x), cos(x), tan(x * 0.1), atan2(x, 1.5 - x)}) {
            const auto parts = from_extended(v);
            add_double(parts.hi);
            add_double(parts.lo);
        }
    }
    const auto slide = from_extended(cos(static_cast<Extended>(0x1.128f08c1eca5cp+1)));
    add_double(slide.hi);
    add_double(slide.lo);
    return h;
}

} // namespace mcr::simulation::dmath

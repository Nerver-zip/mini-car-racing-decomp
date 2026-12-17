#pragma once

// Deterministic elementary functions for the shared simulation (MCR-18).
//
// Platform math libraries disagree in the last bit: on the same inputs,
// glibc 2.39 and 2.44 differ for atanf/atan2f, and MinGW-w64 differs from
// glibc for sin, cos, tan, atan, atan2, hypot, pow, sinf, cosf, sinl and
// cosl (analysis/evidence/MCR-18-DETERMINISM.md). A last bit can decide a
// collision or a flag, so LAN peers must not depend on the host library.
//
// Every function here uses only IEEE-754 binary64 +, -, *, / and sqrt in
// round-to-nearest (double-double arithmetic, no FMA, no table lookups
// from the C library), so it gives the same bits on any conforming target.
//
// Semantics by argument type, matching the std:: overload that it replaces:
// * float and double: correctly rounded to the argument type (the nearest
//   portable equivalent of the glibc results the reconstruction was
//   certified with; glibc itself is not always correctly rounded).
// * long double: the original x87 instruction model. FSIN, FCOS and FPTAN
//   reduce by the 66-bit pi/2 the instruction uses; FPATAN and the rest do
//   not reduce. The result is rounded once to a 64-bit significand. On x86
//   that is exactly the long double value; elsewhere it is converted.
// Results are accurate to about 2^-100 before the final rounding, so a
// wrong rounding needs an input within that distance of a rounding
// boundary. Trigonometric arguments beyond 2^28 in magnitude (far outside
// any simulated angle) are folded by the binary64 2*pi: deterministic, but
// not accurate.

#include <cstdint>
#include <type_traits>

namespace mcr::simulation::dmath {

struct DoubleDouble {
    double hi{};
    double lo{};
};

// High-precision values (|error| <~ 2^-100 relative, except tiny results
// of reductions with absolute error ~ 2^-150).
[[nodiscard]] DoubleDouble sin_dd(DoubleDouble x) noexcept;
[[nodiscard]] DoubleDouble cos_dd(DoubleDouble x) noexcept;
[[nodiscard]] DoubleDouble tan_dd(DoubleDouble x) noexcept;
// x87 FSIN/FCOS/FPTAN model: reduce with the 66-bit pi/2, as the FPU does.
[[nodiscard]] DoubleDouble sin_x87_dd(DoubleDouble x) noexcept;
[[nodiscard]] DoubleDouble cos_x87_dd(DoubleDouble x) noexcept;
[[nodiscard]] DoubleDouble tan_x87_dd(DoubleDouble x) noexcept;
[[nodiscard]] DoubleDouble atan_dd(DoubleDouble x) noexcept;
[[nodiscard]] DoubleDouble atan2_dd(DoubleDouble y, DoubleDouble x) noexcept;
[[nodiscard]] DoubleDouble hypot_dd(double x, double y) noexcept;
[[nodiscard]] DoubleDouble pow_dd(double x, double y) noexcept;  // x > 0, finite

// Correct rounding of a double-double to binary32, binary64 and a 64-bit
// significand (x87 extended). The last returns the rounded value as an
// exact double-double.
[[nodiscard]] float round_to_float(DoubleDouble v) noexcept;
[[nodiscard]] double round_to_double(DoubleDouble v) noexcept;
[[nodiscard]] DoubleDouble round_to_extended(DoubleDouble v) noexcept;
[[nodiscard]] long double to_long_double(DoubleDouble v) noexcept;
[[nodiscard]] DoubleDouble from_long_double(long double v) noexcept;

// Square root is exact in IEEE-754, but a C library may compute it with
// x87 FSQRT at the pinned 64-bit precision and round twice (MinGW-w64
// libmingwex sqrt, called by unoptimized builds). The builtins compile to
// SQRTSD/SQRTSS/FSQRT (or the ARM64 FSQRT) when -fno-math-errno is set,
// which the build does for every GCC/Clang target.
[[nodiscard]] inline float sqrt(float x) noexcept { return __builtin_sqrtf(x); }
[[nodiscard]] inline double sqrt(double x) noexcept { return __builtin_sqrt(x); }
[[nodiscard]] inline long double sqrt(long double x) noexcept { return __builtin_sqrtl(x); }

// std::-compatible overloads. Special values (NaN, infinities, signed
// zeros) follow C Annex F for the cases the simulation can produce.
[[nodiscard]] float sin(float x) noexcept;
[[nodiscard]] double sin(double x) noexcept;
[[nodiscard]] long double sin(long double x) noexcept;
[[nodiscard]] float cos(float x) noexcept;
[[nodiscard]] double cos(double x) noexcept;
[[nodiscard]] long double cos(long double x) noexcept;
[[nodiscard]] float tan(float x) noexcept;
[[nodiscard]] double tan(double x) noexcept;
[[nodiscard]] long double tan(long double x) noexcept;
[[nodiscard]] float atan(float x) noexcept;
[[nodiscard]] double atan(double x) noexcept;
[[nodiscard]] long double atan(long double x) noexcept;
[[nodiscard]] float atan2(float y, float x) noexcept;
[[nodiscard]] double atan2(double y, double x) noexcept;
[[nodiscard]] long double atan2(long double y, long double x) noexcept;
[[nodiscard]] float hypot(float x, float y) noexcept;
[[nodiscard]] double hypot(double x, double y) noexcept;
[[nodiscard]] double pow(double x, double y) noexcept;

// Mixed float/double calls resolve as std:: would (to double).
template <typename A, typename B>
[[nodiscard]] double atan2(A y, B x) noexcept
    requires(!std::is_same_v<A, B>)
{
    return atan2(static_cast<double>(y), static_cast<double>(x));
}
template <typename A, typename B>
[[nodiscard]] double hypot(A x, B y) noexcept
    requires(!std::is_same_v<A, B>)
{
    return hypot(static_cast<double>(x), static_cast<double>(y));
}

// FNV-1a digest of a fixed input set through every overload. Peers with
// the same simulation build and conforming arithmetic report the same
// value; it goes into the LAN compatibility check.
[[nodiscard]] std::uint64_t self_test_digest() noexcept;

// self_test_digest combined with a probe of the build's own long double,
// float and double arithmetic in the simulation float environment (x87
// precision and rounding on x86). Builds whose simulation would round any
// of these differently report different values. Carried by the LAN
// compatibility check (lan::Compatibility::arithmetic).
[[nodiscard]] std::uint64_t arithmetic_fingerprint() noexcept;

} // namespace mcr::simulation::dmath

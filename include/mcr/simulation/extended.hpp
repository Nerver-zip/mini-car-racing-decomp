#pragma once

// The x87 extended type of the original's arithmetic: a 64-bit significand
// with round-to-nearest-even. GCC and Clang on x86 have it as `long double`,
// and `Extended` is that type there. Other targets have a different
// `long double` (binary128 on ARM64 Linux and Android), which rounds
// differently, so they use SoftExtended. Both give the same bits for +, -,
// *, /, square root, comparisons and conversions
// (tests/simulation/extended_test.cpp).
//
// SoftExtended does not model exponents beyond 15 bits, x87 denormals or NaN
// payloads. Values that come from binary32 and binary64 stay far inside.

#include <bit>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstdint>
#include <limits>

#if defined(__LDBL_MANT_DIG__) && __LDBL_MANT_DIG__ == 64 && !defined(MCR_SOFT_EXTENDED)
#define MCR_NATIVE_EXTENDED 1
#else
#define MCR_NATIVE_EXTENDED 0
#endif

namespace mcr::simulation {

#if defined(__SIZEOF_INT128__)
class SoftExtended {
  public:
    constexpr SoftExtended() noexcept = default;
    constexpr SoftExtended(double value) noexcept {
        const auto bits = std::bit_cast<std::uint64_t>(value);
        const auto field = static_cast<int>((bits >> 52U) & 0x7ffU);
        const auto fraction = bits & ((std::uint64_t{1} << 52U) - 1U);
        negative_ = (bits >> 63U) != 0U;
        if (field == 0x7ff) {
            kind_ = fraction ? Kind::nan : Kind::infinite;
        } else if (field || fraction) {
            // value = significand * 2^exponent, bit 63 of the significand set.
            const auto whole = field ? fraction | (std::uint64_t{1} << 52U) : fraction;
            const int shift = std::countl_zero(whole);
            kind_ = Kind::finite;
            significand_ = whole << shift;
            exponent_ = (field ? field : 1) - 1075 - shift;
        }
    }
    constexpr SoftExtended(float value) noexcept : SoftExtended(static_cast<double>(value)) {}
    template <std::integral Integer> constexpr SoftExtended(Integer value) noexcept {
        std::uint64_t magnitude = static_cast<std::uint64_t>(value);
        if constexpr (std::signed_integral<Integer>) {
            negative_ = value < 0;
            if (negative_)
                magnitude = 0U - magnitude;
        }
        if (!magnitude)
            return;
        const int shift = std::countl_zero(magnitude);
        kind_ = Kind::finite;
        significand_ = magnitude << shift;
        exponent_ = -shift;
    }

    explicit constexpr operator double() const noexcept {
        return std::bit_cast<double>(pack<std::uint64_t, 52, 1023>());
    }
    explicit constexpr operator float() const noexcept {
        return std::bit_cast<float>(pack<std::uint32_t, 23, 127>());
    }
    // Truncates toward zero. The value must fit, as for the built-in types.
    template <std::integral Integer> explicit constexpr operator Integer() const noexcept {
        if (kind_ != Kind::finite || exponent_ <= -64)
            return 0;
        const auto magnitude = exponent_ <= 0 ? significand_ >> -exponent_ : significand_;
        return static_cast<Integer>(negative_ ? 0U - magnitude : magnitude);
    }

    constexpr SoftExtended operator-() const noexcept {
        auto result = *this;
        result.negative_ = !negative_;
        return result;
    }
    friend constexpr SoftExtended operator+(SoftExtended a, SoftExtended b) noexcept {
        if (a.kind_ == Kind::nan || b.kind_ == Kind::nan)
            return not_a_number();
        if (a.kind_ == Kind::infinite)
            return b.kind_ == Kind::infinite && a.negative_ != b.negative_ ? not_a_number() : a;
        if (b.kind_ == Kind::infinite)
            return b;
        if (a.kind_ == Kind::zero && b.kind_ == Kind::zero) {
            a.negative_ = a.negative_ && b.negative_;
            return a;
        }
        if (a.kind_ == Kind::zero)
            return b;
        if (b.kind_ == Kind::zero)
            return a;
        if (a.exponent_ < b.exponent_ ||
            (a.exponent_ == b.exponent_ && a.significand_ < b.significand_)) {
            const auto larger = b;
            b = a;
            a = larger;
        }
        // One free bit above for the carry, 63 below for the shifted operand.
        const auto x = Wide{a.significand_} << 63U;
        auto y = Wide{b.significand_} << 63U;
        const int distance = a.exponent_ - b.exponent_;
        if (distance > 126) {
            y = 1U;
        } else if (distance > 0) {
            const bool lost = (y & ((Wide{1} << distance) - 1U)) != 0U;
            y = (y >> distance) | static_cast<Wide>(lost);
        }
        const auto sum = a.negative_ == b.negative_ ? x + y : x - y;
        return sum ? rounded(a.negative_, sum, a.exponent_ - 63, false) : SoftExtended{};
    }
    friend constexpr SoftExtended operator-(SoftExtended a, SoftExtended b) noexcept {
        return a + -b;
    }
    friend constexpr SoftExtended operator*(SoftExtended a, SoftExtended b) noexcept {
        const bool negative = a.negative_ != b.negative_;
        if (a.kind_ == Kind::nan || b.kind_ == Kind::nan ||
            (a.kind_ == Kind::infinite && b.kind_ == Kind::zero) ||
            (a.kind_ == Kind::zero && b.kind_ == Kind::infinite))
            return not_a_number();
        if (a.kind_ != Kind::finite || b.kind_ != Kind::finite) {
            auto result = a.kind_ == Kind::finite ? b : a;
            result.negative_ = negative;
            return result;
        }
        return rounded(negative, Wide{a.significand_} * b.significand_,
                       a.exponent_ + b.exponent_, false);
    }
    friend constexpr SoftExtended operator/(SoftExtended a, SoftExtended b) noexcept {
        const bool negative = a.negative_ != b.negative_;
        if (a.kind_ == Kind::nan || b.kind_ == Kind::nan ||
            (a.kind_ == b.kind_ && a.kind_ != Kind::finite))
            return not_a_number();
        if (a.kind_ != Kind::finite || b.kind_ != Kind::finite) {
            SoftExtended result;
            result.negative_ = negative;
            result.kind_ = a.kind_ == Kind::infinite || b.kind_ == Kind::zero ? Kind::infinite
                                                                             : Kind::zero;
            return result;
        }
        const Wide divisor = b.significand_;
        const auto dividend = Wide{a.significand_} << 64U;
        const auto rest = (dividend % divisor) << 2U;
        const auto quotient = ((dividend / divisor) << 2U) | (rest / divisor);
        return rounded(negative, quotient, a.exponent_ - b.exponent_ - 66, rest % divisor != 0U);
    }
    SoftExtended &operator+=(SoftExtended other) noexcept { return *this = *this + other; }
    SoftExtended &operator-=(SoftExtended other) noexcept { return *this = *this - other; }
    SoftExtended &operator*=(SoftExtended other) noexcept { return *this = *this * other; }
    SoftExtended &operator/=(SoftExtended other) noexcept { return *this = *this / other; }

    friend constexpr std::partial_ordering operator<=>(SoftExtended a, SoftExtended b) noexcept {
        if (a.kind_ == Kind::nan || b.kind_ == Kind::nan)
            return std::partial_ordering::unordered;
        if (a.kind_ == Kind::zero && b.kind_ == Kind::zero)
            return std::partial_ordering::equivalent;
        if (a.side() != b.side())
            return a.side() <=> b.side();
        auto order = a.kind_ <=> b.kind_;
        if (order == 0)
            order = a.exponent_ <=> b.exponent_;
        if (order == 0)
            order = a.significand_ <=> b.significand_;
        return a.negative_ ? 0 <=> order : order;
    }
    friend constexpr bool operator==(SoftExtended a, SoftExtended b) noexcept {
        return (a <=> b) == 0;
    }

    [[nodiscard]] friend constexpr bool is_finite(SoftExtended x) noexcept {
        return x.kind_ == Kind::finite || x.kind_ == Kind::zero;
    }
    [[nodiscard]] friend constexpr SoftExtended absolute(SoftExtended x) noexcept {
        x.negative_ = false;
        return x;
    }
    [[nodiscard]] friend constexpr SoftExtended truncated(SoftExtended x) noexcept {
        if (x.kind_ != Kind::finite || x.exponent_ >= 0)
            return x;
        if (x.exponent_ <= -64)
            return x * SoftExtended{};
        x.significand_ &= ~((std::uint64_t{1} << -x.exponent_) - 1U);
        return x;
    }
    [[nodiscard]] friend constexpr SoftExtended square_root(SoftExtended x) noexcept {
        if (x.kind_ == Kind::zero || (x.kind_ == Kind::infinite && !x.negative_))
            return x;
        if (x.kind_ == Kind::nan || x.negative_)
            return not_a_number();
        // An even exponent and a radicand of 127 or 128 bits: 64 result bits.
        const unsigned shift = x.exponent_ % 2 ? 63U : 64U;
        const auto radicand = Wide{x.significand_} << shift;
        std::uint64_t root = 0U;
        for (int bit = 63; bit >= 0; --bit) {
            const auto trial = root | (std::uint64_t{1} << bit);
            if (Wide{trial} * trial <= radicand)
                root = trial;
        }
        // Halfway is not reachable: (root + 1/2)^2 is never an integer.
        const bool above = radicand - Wide{root} * root > root;
        return rounded(false, (Wide{root} << 1U) | static_cast<Wide>(above),
                       (x.exponent_ - static_cast<int>(shift)) / 2 - 1, above);
    }

  private:
    enum class Kind : std::uint8_t { zero, finite, infinite, nan };
    __extension__ using Wide = unsigned __int128;

    static constexpr SoftExtended not_a_number() noexcept {
        SoftExtended result;
        result.kind_ = Kind::nan;
        return result;
    }
    // Rounds value * 2^exponent, where `more` adds a nonzero part below it.
    static constexpr SoftExtended rounded(bool negative, Wide value, int exponent,
                                          bool more) noexcept {
        const auto high = static_cast<std::uint64_t>(value >> 64U);
        const int width = high ? 128 - std::countl_zero(high)
                               : 64 - std::countl_zero(static_cast<std::uint64_t>(value));
        SoftExtended result;
        result.kind_ = Kind::finite;
        result.negative_ = negative;
        const int drop = width - 64;
        if (drop <= 0) {
            result.significand_ = static_cast<std::uint64_t>(value) << -drop;
            result.exponent_ = exponent + drop;
            return result;
        }
        auto kept = value >> drop;
        const auto below = value & ((Wide{1} << drop) - 1U);
        const auto half = Wide{1} << (drop - 1);
        if (below > half || (below == half && (more || (kept & 1U) != 0U)))
            ++kept;
        const bool carried = (kept >> 64U) != 0U;
        result.significand_ = static_cast<std::uint64_t>(carried ? kept >> 1U : kept);
        result.exponent_ = exponent + drop + static_cast<int>(carried);
        return result;
    }
    // One rounding from the 64-bit significand, also into the subnormals.
    template <typename Bits, int fraction_bits, int bias>
    [[nodiscard]] constexpr Bits pack() const noexcept {
        constexpr int width = static_cast<int>(sizeof(Bits)) * 8;
        const auto sign = static_cast<Bits>(static_cast<Bits>(negative_) << (width - 1));
        constexpr auto infinity = static_cast<Bits>(static_cast<Bits>(2 * bias + 1)
                                                    << fraction_bits);
        if (kind_ == Kind::zero)
            return sign;
        if (kind_ == Kind::infinite)
            return sign | infinity;
        if (kind_ == Kind::nan)
            return infinity | static_cast<Bits>(Bits{1} << (fraction_bits - 1));
        int field = exponent_ + 63 + bias;
        int drop = 63 - fraction_bits;
        if (field <= 0) {
            drop += 1 - field;
            field = 0;
        }
        if (drop > 64)
            return sign;
        auto kept = drop == 64 ? 0U : significand_ >> drop;
        const auto below = drop == 64 ? significand_
                                      : significand_ & ((std::uint64_t{1} << drop) - 1U);
        const auto half = std::uint64_t{1} << (drop - 1);
        if (below > half || (below == half && (kept & 1U) != 0U))
            ++kept;
        // The hidden bit, or a carry out of the fraction, adds to the field.
        const auto base = static_cast<std::uint64_t>(field ? field - 1 : 0) << fraction_bits;
        const auto magnitude = base + kept;
        return sign | (field > 2 * bias || magnitude >= infinity ? infinity
                                                                 : static_cast<Bits>(magnitude));
    }
    [[nodiscard]] constexpr int side() const noexcept {
        return kind_ == Kind::zero ? 0 : negative_ ? -1 : 1;
    }

    std::uint64_t significand_{};
    std::int32_t exponent_{};
    Kind kind_{Kind::zero};
    bool negative_{};
};
#endif

#if MCR_NATIVE_EXTENDED
using Extended = long double;
[[nodiscard]] inline bool is_finite(long double x) noexcept { return std::isfinite(x); }
[[nodiscard]] inline long double absolute(long double x) noexcept { return std::fabs(x); }
[[nodiscard]] inline long double truncated(long double x) noexcept { return std::trunc(x); }
[[nodiscard]] inline long double square_root(long double x) noexcept {
    return __builtin_sqrtl(x);
}
#else
using Extended = SoftExtended;
#endif

} // namespace mcr::simulation

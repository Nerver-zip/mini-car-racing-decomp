#pragma once

#include <cstdint>

namespace mcr::simulation {

// The shared simulation is validated with round-to-nearest SSE arithmetic
// without flush-to-zero or denormals-are-zero, and on x86 with the x87 unit
// at 64-bit precision (control word 0x37F: Linux and the MinGW-w64 CRT
// default). Windows x64 may start threads at 53-bit x87 precision (0x27F),
// which would change every `long double` expression. Each step entry point
// pins the environment for its duration and restores the caller's on exit,
// so rendering, audio and the host process keep their own settings.
class [[maybe_unused]] SimulationFloatEnvironment {
  public:
#if (defined(__GNUC__) || defined(__clang__)) && (defined(__i386__) || defined(__x86_64__))
    SimulationFloatEnvironment() noexcept {
        __asm__ volatile("fnstcw %0" : "=m"(x87_));
        __asm__ volatile("stmxcsr %0" : "=m"(sse_));
        // Precision control 11 (64-bit), rounding control 00 (nearest).
        const std::uint16_t x87 = static_cast<std::uint16_t>((x87_ & ~0x0F00U) | 0x0300U);
        // Rounding 00 (nearest), FTZ (bit 15) and DAZ (bit 6) off.
        const std::uint32_t sse = sse_ & ~(0x6000U | 0x8000U | 0x0040U);
        if (x87 != x87_)
            __asm__ volatile("fldcw %0" : : "m"(x87) : "memory");
        if (sse != sse_)
            __asm__ volatile("ldmxcsr %0" : : "m"(sse) : "memory");
        changed_ = x87 != x87_ || sse != sse_;
    }
    ~SimulationFloatEnvironment() {
        if (changed_) {
            __asm__ volatile("fldcw %0" : : "m"(x87_) : "memory");
            __asm__ volatile("ldmxcsr %0" : : "m"(sse_) : "memory");
        }
    }
    // Diagnostics: the x87 control word and MXCSR this guard found.
    [[nodiscard]] std::uint16_t caller_x87() const noexcept { return x87_; }
    [[nodiscard]] std::uint32_t caller_sse() const noexcept { return sse_; }

  private:
    std::uint16_t x87_{};
    std::uint32_t sse_{};
    bool changed_{};
#else
    // Other targets (ARM64) default to round-to-nearest without flushing.
    SimulationFloatEnvironment() noexcept = default;
#endif
    SimulationFloatEnvironment(const SimulationFloatEnvironment &) = delete;
    SimulationFloatEnvironment &operator=(const SimulationFloatEnvironment &) = delete;
};

} // namespace mcr::simulation

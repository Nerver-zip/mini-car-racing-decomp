#pragma once

#include <utility>

namespace mcr::simulation {

// A pointer to a neighbour (the course, a shared random stream, the object
// clock). Assigning an object copies its state but not where it is wired:
// the target keeps its own neighbours. Two races built the same way can
// then take over each other's state with ordinary member-wise assignment.
template <class T> class Binding {
  public:
    constexpr Binding(T *target = nullptr) noexcept : target_(target) {}
    constexpr Binding(const Binding &) noexcept = default;
    constexpr Binding &operator=(const Binding &) noexcept { return *this; }
    constexpr Binding &operator=(T *target) noexcept {
        target_ = target;
        return *this;
    }
    [[nodiscard]] constexpr T &operator*() const noexcept { return *target_; }
    [[nodiscard]] constexpr T *operator->() const noexcept { return target_; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return target_ != nullptr; }

  private:
    T *target_;
};

// The same rule for a container whose elements point into their owner.
template <class T> struct Wired : T {
    using T::T;
    constexpr Wired() = default;
    constexpr Wired(const Wired &) = default;
    constexpr Wired &operator=(const Wired &) noexcept { return *this; }
};

} // namespace mcr::simulation

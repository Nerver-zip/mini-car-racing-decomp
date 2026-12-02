#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

// Portable intro pacing and skip rules of the original video player
// (FUN_0044e900 and the window procedure at 0x426050); evidence in
// analysis/evidence/FRONTEND-INTRO-DECODER.md. No SDL, clock or files.
namespace mcr::app {

struct IntroTiming {
    std::uint32_t frames_per_second{};
    std::uint32_t total_frames{};
};

// MSD0 header: u16 frame rate at +0x0A, u32 frame count at +0x14. Short
// headers give zeros.
[[nodiscard]] constexpr IntroTiming intro_timing(
    std::span<const std::byte> header) noexcept {
    if (header.size() < 0x18U) return {};
    const auto byte = [&](std::size_t at) {
        return static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(header[at]));
    };
    return {byte(0x0A) | byte(0x0B) << 8U,
            byte(0x14) | byte(0x15) << 8U | byte(0x16) << 16U | byte(0x17) << 24U};
}

enum class IntroFrameAction { wait, present, drop };

// The wall clock alone drives the video; the audio position is never read.
// The due position is elapsed_ms * fps / 1000 in 32-bit unsigned arithmetic
// (0x44e9e4..0x44e9fb). A frame waits until its position is reached, is shown
// when at most one position late and is otherwise dropped undecoded
// (0x44ea00..0x44ea39).
[[nodiscard]] constexpr IntroFrameAction intro_frame_action(
    std::uint32_t frame, std::uint32_t elapsed_ms,
    const IntroTiming& timing) noexcept {
    const std::uint32_t position =
        elapsed_ms * timing.frames_per_second / 1000U;
    if (position < frame) return IntroFrameAction::wait;
    if (position > frame + 1U || position > timing.total_frames)
        return IntroFrameAction::drop;
    return IntroFrameAction::present;
}

enum class IntroInput {
    key_down,         // WM_KEYDOWN, auto-repeat included: skips
    system_key_down,  // WM_SYSKEYDOWN (Alt, F10, Alt+key): no effect
    key_up,
    left_button_up,   // WM_LBUTTONUP: skips
    other_pointer,    // presses, other buttons, motion, wheel: no effect
};

[[nodiscard]] constexpr bool intro_input_skips(IntroInput input) noexcept {
    return input == IntroInput::key_down || input == IntroInput::left_button_up;
}

// The original message pump waits after deactivation and returns 2 on
// reactivation. A focus-gained event on startup alone must not skip the intro.
class IntroActivation {
public:
    constexpr void lost() noexcept { inactive_ = true; }
    [[nodiscard]] constexpr bool gained() noexcept {
        const bool was_inactive = inactive_;
        inactive_ = false;
        return was_inactive;
    }
    [[nodiscard]] constexpr bool inactive() const noexcept { return inactive_; }

private:
    bool inactive_{};
};

enum class IntroPoll { none, skip, quit };
enum class IntroEnd { completed, skipped, quit };

// Host: IntroPoll poll(); std::uint32_t elapsed_ms(); void idle();
// void present(std::uint32_t frame); void drop(std::uint32_t frame).
// Input is read once before each frame, not while waiting for it, and the
// intro ends as soon as the last frame has been handled: its remaining audio
// is not waited for (0x44eb4a..0x44eb81).
template <typename Host>
IntroEnd run_intro(const IntroTiming& timing, std::uint32_t frames, Host& host) {
    for (std::uint32_t frame = 0U; frame < frames; ++frame) {
        const IntroPoll poll = host.poll();
        if (poll == IntroPoll::quit) return IntroEnd::quit;
        if (poll == IntroPoll::skip) return IntroEnd::skipped;
        IntroFrameAction action;
        while ((action = intro_frame_action(frame, host.elapsed_ms(), timing)) ==
               IntroFrameAction::wait)
            host.idle();
        if (action == IntroFrameAction::present)
            host.present(frame);
        else
            host.drop(frame);
    }
    return IntroEnd::completed;
}

}  // namespace mcr::app

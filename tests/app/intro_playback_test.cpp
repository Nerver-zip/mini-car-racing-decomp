#include "mcr/app/intro_playback.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
using namespace mcr::app;

void check(bool value, const char* what) {
    if (!value) {
        std::cerr << "failed: " << what << '\n';
        std::exit(1);
    }
}

struct FakeHost {
    std::uint32_t now{};
    std::uint32_t step{10U};
    std::uint32_t stall_before{~0U};  // frame index whose poll is delayed
    std::uint32_t stall_ms{};
    std::uint32_t end_after_polls{~0U};
    IntroPoll end{IntroPoll::skip};
    std::uint32_t polls{};
    std::vector<std::uint32_t> shown, shown_at, dropped;
    IntroPoll poll() {
        if (polls == stall_before) now += stall_ms;
        return polls++ == end_after_polls ? end : IntroPoll::none;
    }
    std::uint32_t elapsed_ms() const { return now; }
    void idle() { now += step; }
    void present(std::uint32_t frame) {
        shown.push_back(frame);
        shown_at.push_back(now);
    }
    void drop(std::uint32_t frame) { dropped.push_back(frame); }
};
}  // namespace

int main() {
    std::array<std::byte, 40> header{};
    header[0x0A] = std::byte{20};
    header[0x14] = std::byte{0x42};
    header[0x15] = std::byte{0x0E};
    const IntroTiming timing = intro_timing(header);
    check(timing.frames_per_second == 20U && timing.total_frames == 3650U,
          "entry 358 header fields");
    check(intro_timing({}).total_frames == 0U, "short header");

    using A = IntroFrameAction;
    check(intro_frame_action(0U, 0U, timing) == A::present, "first frame at once");
    check(intro_frame_action(1U, 49U, timing) == A::wait, "wait to 50 ms");
    check(intro_frame_action(1U, 50U, timing) == A::present, "due at 50 ms");
    check(intro_frame_action(1U, 149U, timing) == A::present, "one late");
    check(intro_frame_action(1U, 150U, timing) == A::drop, "two late");
    check(intro_frame_action(3649U, 182'449U, timing) == A::wait, "last waits");
    check(intro_frame_action(3649U, 182'450U, timing) == A::present, "last due");

    {
        FakeHost host;
        check(run_intro(timing, 100U, host) == IntroEnd::completed, "completes");
        check(host.shown.size() == 100U && host.dropped.empty(), "all shown");
        for (std::uint32_t i = 0U; i < 100U; ++i)
            check(host.shown_at[i] == i * 50U, "absolute 50 ms schedule");
        check(host.now == 99U * 50U, "no tail wait");
    }
    {
        // A 300 ms stall drops the late frames and returns to the schedule.
        FakeHost host;
        host.stall_before = 10U;
        host.stall_ms = 300U;
        check(run_intro(timing, 30U, host) == IntroEnd::completed, "stall");
        check((host.dropped == std::vector<std::uint32_t>{10U, 11U, 12U, 13U}),
              "late frames dropped");
        check(host.shown[10] == 14U && host.shown_at[11] == 15U * 50U,
              "schedule not shifted");
    }
    {
        FakeHost host;
        host.end_after_polls = 5U;
        check(run_intro(timing, 30U, host) == IntroEnd::skipped, "skip");
        check(host.shown.size() == 5U && host.now == 200U,
              "polled before waiting");
        FakeHost closed;
        closed.end_after_polls = 0U;
        closed.end = IntroPoll::quit;
        check(run_intro(timing, 30U, closed) == IntroEnd::quit, "quit");
    }
    {
        IntroActivation activation;
        check(!activation.gained(), "initial focus does not skip");
        activation.lost();
        check(activation.inactive(), "focus loss waits");
        check(activation.gained(), "reactivation skips");
        check(!activation.inactive() && !activation.gained(),
              "reactivation clears inactive state");
    }
    check(intro_input_skips(IntroInput::key_down), "key down skips");
    check(intro_input_skips(IntroInput::left_button_up), "left release skips");
    check(!intro_input_skips(IntroInput::system_key_down), "system key");
    check(!intro_input_skips(IntroInput::key_up), "key release");
    check(!intro_input_skips(IntroInput::other_pointer), "other pointer");
    return 0;
}

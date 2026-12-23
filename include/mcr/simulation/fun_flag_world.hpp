#pragma once

#include "mcr/simulation/binding.hpp"
#include "mcr/simulation/course_segment_crossing.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"
#include "mcr/simulation/fun_object_buckets.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

struct FunCaptureLine { CoursePoint2D start; CoursePoint2D end; };
struct FunFlagVehicle {
    const OriginalVehicleState* state{};
    const OriginalVehicleParameters* params{};
    float probe_half_extent{};
};

// World objectives only: no SDL, no fabricated pickups or combat events.
// Candidate face ordering depends on the native spatial collector and the
// caller can supply a reproducible seed or share the game-world RNG.
class FunFlagWorld {
public:
    FunFlagWorld(std::vector<FunObjectiveCandidate> candidates,
                 std::optional<FunCaptureLine> capture_line,
                 std::uint32_t random_seed);
    void reset() noexcept;
    // Bind only before placing a flag; nullptr detaches and releases its slot.
    void use_shared_object_clock(FunObjectClock* clock) noexcept;
    [[nodiscard]] bool allocation_evicted() const noexcept { return allocation_evicted_; }
    // The caller owns the shared state and outlives this world.
    void use_shared_rng(std::uint32_t& state, PickupObserver observer = {}) noexcept {
        shared_rng_ = &state;
        observer_ = observer;
    }
    // Call after an explicit reposition/teleport so the next sample starts
    // from the new pose instead of treating the jump as a swept crossing.
    void reset_probe_history() noexcept;
    // Sample movement and object contact before vehicle destruction; the
    // coordinator evaluates capture and publishes possession afterward.
    void stage_update(FunModeSession& session, std::span<const FunFlagVehicle> vehicles);
    // Samples probes, handles validated physical pickup/capture and replaces
    // a flag whose carrier is inactive. Session::tick is called separately.
    void update(FunModeSession& session, std::span<const FunFlagVehicle> vehicles);
    [[nodiscard]] std::optional<FunObjectiveCandidate> ground_flag() const { return ground_flag_; }
    [[nodiscard]] bool has_capture_line() const noexcept { return capture_line_.has_value(); }
    [[nodiscard]] bool placement_failed() const noexcept { return placement_failed_; }
    // The participant that collected the ground flag in the most recent update(), if any. The original's
    // kind-23 contact branch (FUN_0040fcd0 at 0x410083) consumes the flag object, stores the car index as
    // the carrier and enqueues key 421 without a position; the live loop plays that cue from this record.
    [[nodiscard]] std::optional<std::size_t> flag_collected_by() const noexcept { return collected_by_; }
    // True when the collection in flag_collected_by() came from the shared object pass, whose
    // ordered cue list already carries key 421 (the drive loop must not enqueue it again).
    [[nodiscard]] bool flag_collected_in_pass() const noexcept { return collected_in_pass_; }

    // Shared object pass (FUN_0040f900 -> FUN_0040fcd0 kind 23). The rear/pickup pass tests the
    // ground flag at its bucket and creation order; stage_update then skips its own contact
    // test for that tick. Without a pass the staged test still applies.
    void begin_object_pass() noexcept { pass_evaluated_ = true; }
    [[nodiscard]] bool pass_open(const FunModeSession& session) const noexcept;
    // Creation order of the ground flag's pool object (0 without a shared clock).
    [[nodiscard]] std::uint64_t pass_order() const noexcept { return flag_slot_ ? flag_slot_->order : 0U; }
    // Tests one participant against the ground flag inside the pass. A hit consumes the flag and
    // makes it the pending pickup; the carrier is assigned by update(), as in the coordinator.
    bool pass_contact(const FunModeSession& session, std::size_t participant,
                      const OriginalVehicleState& car, const OriginalVehicleParameters& params);

private:
    struct Probes {
        std::array<CoursePoint2D, 2> previous{};
        std::array<CoursePoint2D, 2> current{};
        bool valid{};
    };
    bool place(std::span<const FunFlagVehicle> vehicles);
    void release_flag_slot() noexcept;
    void stage_contact(FunModeSession& session, std::span<const FunFlagVehicle> vehicles);
    std::vector<FunObjectiveCandidate> candidates_;
    std::optional<FunCaptureLine> capture_line_;
    std::uint32_t initial_seed_{};
    std::uint32_t rng_state_{};
    Binding<std::uint32_t> shared_rng_{};
    PickupObserver observer_{};
    Binding<FunObjectClock> object_clock_{};
    std::optional<FunObjectClock::Handle> flag_slot_;
    bool allocation_evicted_{};
    std::optional<FunObjectiveCandidate> ground_flag_;
    std::optional<std::size_t> pending_contact_;
    std::vector<Probes> probes_;
    bool update_staged_{};
    std::optional<std::size_t> collected_by_;
    bool collected_in_pass_{};
    bool pending_from_pass_{};
    bool pass_evaluated_{};
    bool loss_requested_{};
    bool placement_failed_{};
};

} // namespace mcr::simulation

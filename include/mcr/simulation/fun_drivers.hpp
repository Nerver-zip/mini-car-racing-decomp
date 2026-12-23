#pragma once

#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/vehicle_fleet.hpp"

namespace mcr::simulation {

// A network arena contains one live vehicle per seat, without lap tracking
// or CPU commands. Seat indices remain stable through respawn and scoring.
class FunDrivers final : public VehicleFleet {
  public:
    FunDrivers(const CourseCollisionWorld &world, std::span<const RaceDriverSetup> grid,
               FunModeSessionConfig config, std::optional<FunFlagWorld> flags,
               std::uint32_t gameplay_rng, FunCosmeticRng *cosmetics = nullptr);
    FunVehicleCollisionReport step(std::span<const RaceRequest> requests,
                                   SkidMarkPool *marks = nullptr,
                                   OriginalSmokePool *smoke = nullptr,
                                   const SkidEmitter &emit_skid = {});

    // Continue from another match over the same grid and arena.
    void resume_from(const FunDrivers &other);

    [[nodiscard]] const FunModeSession &session() const noexcept { return session_; }
    [[nodiscard]] const auto &flags() const noexcept { return flags_; }
    [[nodiscard]] const auto &flag_position() const noexcept { return flag_position_; }
    [[nodiscard]] auto gameplay_state() const noexcept { return gameplay_rng_; }
    [[nodiscard]] bool retired(std::size_t i) const { return retired_.at(i); }
    [[nodiscard]] std::size_t rank(std::size_t i) const { return ranks_.at(i); }
    [[nodiscard]] std::optional<std::size_t> place(std::size_t i) const {
        if (!car(i).finish_lock)
            return std::nullopt;
        return places_.at(i);
    }
    [[nodiscard]] auto standings() const {
        return session_.standings(std::span(ranks_).first(size()));
    }
    [[nodiscard]] auto score_events() const noexcept { return std::span(score_events_); }
    [[nodiscard]] int countdown_stage() const noexcept;
    [[nodiscard]] bool ready_for_results() const noexcept {
        return session_.finished() && session_.finish_runout_remaining() <= 1;
    }

  private:
    FunDrivers &operator=(const FunDrivers &) = default;
    void begin(std::size_t i, const RaceRequest &request);
    void end(std::size_t i);
    void publish_ranks();
    FunModeSession session_;
    std::uint32_t gameplay_rng_;
    std::optional<FunFlagWorld> flags_;
    formats::AsphaltDuellCoursePoint flag_position_{};
    std::vector<FunVehicleLifecycle> lifecycle_;
    Wired<std::vector<FunFlagVehicle>> probes_;
    std::vector<FunScoreEvent> score_events_;
    std::array<bool, 8> retired_{};
    std::array<std::uint8_t, 8> ranks_{}, places_{};
};

} // namespace mcr::simulation

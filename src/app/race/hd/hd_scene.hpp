#pragma once

// MCRE-02 proof of concept: an experimental race view that draws the running
// race with OpenGL at the output resolution. It only reads simulation state.
// Enabled by MCR_HD_PACKS=<directory with *.pack>; without it nothing changes.

#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <SDL3/SDL.h>
#include <cstdint>
#include <memory>

namespace mcr::app::race {

struct DriveScene;

class HdScene {
  public:
    [[nodiscard]] static std::unique_ptr<HdScene> create(DriveScene &drive);
    ~HdScene();
    HdScene(const HdScene &) = delete;
    HdScene &operator=(const HdScene &) = delete;

    [[nodiscard]] bool key(SDL_Keycode key);
    // Fixed race ticks per frame for recordings, 0 for real time.
    [[nodiscard]] std::uint32_t steps_per_frame() const noexcept;
    // Lets the original computer driver steer the player's car for demos.
    void drive_input(simulation::OriginalVehicleInput &input,
                     const simulation::OriginalVehicleState &state,
                     const simulation::TimeTrialSession *trial);
    void add_skid(const simulation::SkidMarkSegment &segment);
    void clear();

    // True when this frame also needs the existing 640x480 renderer.
    [[nodiscard]] bool needs_baseline() const noexcept;
    void begin_frame();
    void update(const simulation::OriginalVehicleState &stepped,
                const simulation::OriginalVehicleState &active,
                const simulation::OriginalSmokePool &smoke);
    // Draws and presents. The baseline picture must be drawn before if needed.
    void render(std::uint64_t tick);

  private:
    struct Impl;
    explicit HdScene(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl;
};

} // namespace mcr::app::race

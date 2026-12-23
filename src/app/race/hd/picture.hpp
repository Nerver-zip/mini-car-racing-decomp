#pragma once

#include "world.hpp"

#include "mcr/hd/stage.hpp"
#include "mcr/hd/tape_player.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/presentation.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace mcr::app::race {

// The whole race picture of Enhanced graphics: every camera, the HUD and
// their place in the window. It replaces the Classic renderer for a race.
class RacePicture {
  public:
    // Null when no Enhanced graphics feature is on, or when this computer
    // cannot draw it. Classic then takes over; the reason goes to the log.
    [[nodiscard]] static std::unique_ptr<RacePicture> create(DriveScene &drive);
    ~RacePicture();

    void update(const simulation::OriginalVehicleState &stepped,
                const simulation::OriginalVehicleState &active);
    [[nodiscard]] const simulation::OriginalVehicleState &stepped() const { return stepped_; }
    [[nodiscard]] const simulation::OriginalVehicleState &active() const { return active_; }
    void add_skid(const simulation::SkidMarkSegment &segment) { world_.add_skid(segment); }
    void clear() { world_.clear(); }
    void render(std::uint64_t tick);
    void present();
    // The window's pixels, top row first.
    [[nodiscard]] std::vector<std::uint8_t> read(int &width, int &height) const;

    // Boxes over the race: freeze() keeps the picture just rendered, and
    // show_box() draws and presents the canvas' steps on top of it.
    void freeze() { stage_.freeze(); }
    [[nodiscard]] render::FrontendCanvas box_canvas() const;
    void show_box(const render::FrontendCanvas &canvas);
    // From window pixels to the 640x480 of the box.
    [[nodiscard]] render::LogicalPoint box_point(float x, float y) const;

  private:
    explicit RacePicture(DriveScene &drive);
    [[nodiscard]] render::Extent output_size() const;
    void draw_views(std::uint64_t tick, const hd::Painter::View &screen);
    void draw_hud(const hd::Painter::View &screen, const simulation::OriginalVehicleState &active,
                  const render::NativeRaceViewport &view);

    DriveScene &drive_;
    Viewer &viewer_;
    hd::Painter painter_;
    hd::ArtStore art_;
    hd::TapePlayer player_;
    RaceWorld world_;
    hd::Stage stage_;
    hd::MenuArt box_art_;
    simulation::OriginalVehicleState stepped_, active_;
};

} // namespace mcr::app::race

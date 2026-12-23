#include "picture.hpp"

#include "race/scene/compositor.hpp"
#include "race/scene/hud_frame.hpp"

#include "mcr/app/championship_viewports.hpp"
#include "mcr/hd/screen.hpp"
#include "mcr/render/presentation.hpp"

#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace mcr::app::race {
namespace {

std::vector<std::byte> read_program(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    std::vector<char> bytes{std::istreambuf_iterator<char>(file), {}};
    if (bytes.empty()) throw std::runtime_error("cannot read the program file");
    const auto data = std::as_bytes(std::span(bytes));
    return {data.begin(), data.end()};
}

hd::ArtStore::ReadEntry reader(Viewer &viewer) {
    return [&viewer](std::size_t resource) {
        if (resource == hd::program_art) return read_program(viewer.options.executable_path);
        return viewer.dat.read(resource, 16U * 1024U * 1024U, "enhanced art source");
    };
}

hd::ArtChoice choice(const EnhancedGraphics &look) {
    if (!look.art) return {};
    return {look.cache, look.recipe, look.scale};
}

hd::Look look_of(const EnhancedGraphics &on, const render::OutputPolicy &output) {
    return {on.native, on.wide, on.filtered, output};
}

} // namespace

std::unique_ptr<RacePicture> RacePicture::create(DriveScene &drive) {
    const auto &options = drive.viewer.options;
    // Controlled comparison targets exist only in the Classic picture.
    if (!options.runtime.graphics.any() || drive.camera_subject_target) return nullptr;
    try {
        return std::unique_ptr<RacePicture>(new RacePicture(drive));
    } catch (const std::exception &error) {
        std::cerr << "enhanced_graphics=off reason=" << error.what() << '\n';
        return nullptr;
    }
}

RacePicture::RacePicture(DriveScene &drive)
    : drive_(drive), viewer_(drive.viewer),
      art_(painter_, reader(viewer_), choice(viewer_.options.runtime.graphics),
           viewer_.wheel_texture),
      player_(painter_, art_), world_(drive, art_),
      stage_(painter_, look_of(viewer_.options.runtime.graphics, viewer_.options.output)) {
    const auto &on = viewer_.options.runtime.graphics;
    std::cout << "enhanced_graphics=on native=" << on.native << " wide=" << on.wide
              << " textures=" << on.art << " filter=" << on.filtered
              << " course_art=" << (world_.enhanced_ground() ? "enhanced" : "original") << '\n';
    if (viewer_.dialogs) {
        const auto &widgets = viewer_.dialogs->widgets;
        box_art_.add(widgets.button, 112, 23, {111, 0});
        box_art_.add(widgets.button_pressed, 112, 23, {112, 0});
        box_art_.add(widgets.button_focused, 112, 23, {113, 0});
        box_art_.add(widgets.list_frame, 200, 20, {114, 0});
    }
    player_.custom = [this](const hd::Tape::Step &step) {
        if (step.tag == hd::MenuArt::pointer) player_.draw_pointer(step, step.x, step.y);
    };
}

RacePicture::~RacePicture() = default;

void RacePicture::update(const simulation::OriginalVehicleState &stepped,
                         const simulation::OriginalVehicleState &active) {
    stepped_ = stepped;
    active_ = active;
}

void RacePicture::draw_views(std::uint64_t tick, const hd::Painter::View &screen) {
    const double wider = screen.shown.width / 640.0;
    const auto show = [&](const render::NativeRaceViewport &part, double height, double focus_y,
                          const auto &active, const auto &stepped, bool split) {
        // Whole output pixels, so neighbouring views neither overlap nor gap.
        const double scale = screen.scale();
        const auto pixel = [&](double at) { return static_cast<int>(std::lround(at * scale)); };
        auto view = screen;
        const int left = pixel(part.x * wider), top = pixel(part.y);
        view.x += left, view.y += top;
        view.width = pixel((part.x + part.width) * wider) - left;
        view.height = pixel(part.y + height) - top;
        view.shown = {0, 0, view.width / scale, view.height / scale};
        world_.draw({view, focus_y, active, stepped, part, split});
    };
    if (!drive_.uses_player_views()) {
        // The world continues below the original's 460 rows, under the HUD.
        const render::NativeRaceViewport full{0, 0, 640, 460, 20, 460, 0, 1};
        show(full, screen.shown.height, 230.0, active_, stepped_, false);
        draw_hud(screen, active_, full);
        return;
    }
    const auto views = championship_viewports(viewer_.frontend_record->local_inputs);
    if (!views || views->count == 0U)
        throw std::runtime_error("split screen has no active views");
    auto &fleet = drive_.fleet;
    const auto center = std::exchange(drive_.camera_center, 0.0F);
    const auto parameters = drive_.vehicle_parameters;
    const auto height = drive_.viewport_height;
    const auto row = drive_.viewport_subject_row;
    const auto restore = [&] {
        drive_.camera_center = center;
        drive_.vehicle_parameters = parameters;
        drive_.viewport_height = height;
        drive_.viewport_subject_row = row;
        viewer_.frame.race_viewport.reset();
    };
    try {
        for (std::size_t i = 0; i < views->count; ++i) {
            const auto subject = views->players[i].race_row;
            const auto &target = views->players[i].target;
            const auto &vehicle = fleet.scenes.at(fleet.scene_for_driver.at(subject));
            const auto &state = fleet.states.at(subject);
            drive_.camera_center =
                simulation::original_model_start_camera_center(vehicle.payload);
            drive_.vehicle_parameters = fleet.parameters.at(subject);
            drive_.viewport_height = target.world_height;
            drive_.viewport_subject_row = subject;
            viewer_.frame.race_viewport = target;
            drive_.adopt_view_hud(subject, tick);
            show(target, target.world_height, target.world_height / 2.0, state, state, true);
            draw_hud(screen, state, target);
        }
    } catch (...) {
        restore();
        throw;
    }
    restore();
}

void RacePicture::draw_hud(const hd::Painter::View &screen,
                           const simulation::OriginalVehicleState &active,
                           const render::NativeRaceViewport &view) {
    if (std::getenv("MCR_QA_CAPTURE_PRE_HUD")) return;
    load_race_hud(drive_);
    load_race_minimap(drive_);
    hd::HudTape tape;
    tape.width = screen.shown.width;
    tape.view = view;
    if (drive_.hud.active)
        make_hud_frame(drive_, active)(tape);
    else if (viewer_.options.sandbox_course && viewer_.options.frontend_session)
        make_solo_fun_hud_frame(drive_, active)(tape);
    painter_.view(screen);
    player_.play(tape);
}

void RacePicture::render(std::uint64_t tick) {
    const auto output = output_size();
    if (output.empty()) return;
    world_.next_frame();
    stage_.show(output, stage_.place(output, stage_.look().wide),
                [&](const hd::Painter::View &screen) { draw_views(tick, screen); });
}

render::Extent RacePicture::output_size() const {
    render::Extent size;
    if (!SDL_GetWindowSizeInPixels(viewer_.renderer.window(), &size.width, &size.height)) return {};
    return size;
}

render::FrontendCanvas RacePicture::box_canvas() const {
    render::FrontendCanvas canvas;
    canvas.record(true);
    return canvas;
}

void RacePicture::show_box(const render::FrontendCanvas &canvas) {
    const auto output = output_size();
    if (output.empty()) return;
    stage_.show(output, stage_.place(output, stage_.look().wide),
                [&](const hd::Painter::View &screen) {
                    stage_.draw_frozen();
                    auto middle = screen;
                    middle.shown.x = -(screen.shown.width - 640) / 2;
                    painter_.view(middle);
                    player_.play(box_art_.tape(canvas.steps()));
                });
    present();
}

render::LogicalPoint RacePicture::box_point(float x, float y) const {
    return render::to_logical(hd::middle_of(stage_.place(output_size(), stage_.look().wide)),
                              {render::frontend_width, render::frontend_height}, x, y);
}

void RacePicture::present() { SDL_GL_SwapWindow(viewer_.renderer.window()); }

std::vector<std::uint8_t> RacePicture::read(int &width, int &height) const {
    if (!SDL_GetWindowSizeInPixels(viewer_.renderer.window(), &width, &height) || width <= 0 ||
        height <= 0)
        throw std::runtime_error("the window has no picture");
    const auto row = static_cast<std::size_t>(width) * 4U;
    std::vector<std::uint8_t> flipped(row * static_cast<std::size_t>(height));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    std::vector<std::uint8_t> pixels;
    pixels.reserve(flipped.size());
    for (std::size_t y = static_cast<std::size_t>(height); y-- > 0U;) {
        const auto line = flipped.begin() + static_cast<std::ptrdiff_t>(y * row);
        pixels.insert(pixels.end(), line, line + static_cast<std::ptrdiff_t>(row));
    }
    return pixels;
}

} // namespace mcr::app::race

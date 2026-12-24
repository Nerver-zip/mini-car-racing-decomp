#include "menu_picture.hpp"

#include "mcr/app/tour_art.hpp"
#include "mcr/hd/screen.hpp"
#include "mcr/render/gl_api.hpp"
#include "mcr/render/native_gl_config.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace mcr::app::frontend {
namespace {

// The archive ends long before this number.
constexpr std::size_t tour_art_id = 60000;

[[noreturn]] void fail(const char *what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

void add_art(hd::MenuArt &art, const MenuAssets &media) {
    const auto id = [](std::size_t resource, std::size_t frame = 0) {
        return formats::ArtId{static_cast<std::uint16_t>(resource),
                              static_cast<std::uint16_t>(frame)};
    };
    for (std::size_t i = 0; i < media.scenes.size(); ++i)
        art.add(media.scenes[i].rgb565, static_cast<int>(media.scenes[i].width),
                static_cast<int>(media.scenes[i].height), id(scene_resource(i)));
    for (std::size_t i = 0; i < media.tour_pictures.size(); ++i)
        art.add(media.tour_pictures[i], tour_picture_width, tour_picture_height,
                id(tour_art_id + i));
    const auto &a = media.art;
    art.add(a.window, 604, 42, id(110));
    art.add(a.button, 112, 23, id(111));
    art.add(a.button_pressed, 112, 23, id(112));
    art.add(a.button_focused, 112, 23, id(113));
    art.add(a.list_frame, 200, 20, id(114));
    art.add(a.text_field, 189, 25, id(115));
    art.add(a.slider_track, 189, 25, id(116));
    art.add(a.slider_thumb, 9, 25, id(117));
    art.add(a.checkbox, 12, 24, id(118));
    art.add(a.combo_arrow, 14, 28, id(119));
    art.add(a.special, frontend_arrow_art_width, frontend_arrow_art_height, id(120));
    art.add(a.special_selected, frontend_arrow_art_width, frontend_arrow_art_height, id(121));
    art.add(a.tab, 112, 23, id(122));
    art.add(a.tab_selected, 112, 23, id(123));
    art.add(a.swap_icon, 16, 20, id(124));
    art.add(a.garage_slot, 68, 52, id(181));
    for (std::size_t i = 0; i < a.emblems.size(); ++i) art.add(a.emblems[i], 62, 44, id(125 + i));
    for (std::size_t i = 0; i < a.rating_emblems.size(); ++i)
        art.add(a.rating_emblems[i], 16, 16, id(138, i));
    // DAT 230, 231 and 232 in one list.
    constexpr std::array<std::size_t, 4> first{0, 9, 14, 18};
    for (std::size_t i = 0; i < a.equipment_icons.size(); ++i) {
        const auto bank = i < first[1] ? 0U : i < first[2] ? 1U : 2U;
        art.add(a.equipment_icons[i], 16, 16, id(230 + bank, i - first[bank]));
    }
    for (std::size_t i = 0; i < a.garage_levels.size(); ++i)
        art.add(a.garage_levels[i], 65, 7, id(180, i));
    for (std::size_t i = 0; i < a.garage_items.size(); ++i)
        art.add(a.garage_items[i], 64, 48, id(158 + i));
    art.add(a.new_league_title, id(155));
}

} // namespace

struct MenuPicture::Drawing {
    hd::Painter painter;
    hd::ArtStore store;
    hd::TapePlayer player;
    hd::Stage stage;
    CarPicture cars;
    hd::Image behind; // the race below a panel

    Drawing(const hd::Look &look, hd::ArtChoice choice, const MenuAssets &media,
            std::optional<render::PinnedWheelTexture> wheel)
        : store(
              painter,
              [path = media.dat_path](std::size_t resource) {
                  return load_dat_resource(path, resource, 16U * 1024U * 1024U);
              },
              std::move(choice), std::move(wheel)),
          player(painter, store), stage(painter, look),
          cars(painter, store, media.dat_path, media.executable_path) {}
    ~Drawing() { hd::Painter::release(behind); }
};

MenuPicture::MenuPicture(SDL_Window *window, const EnhancedGraphics &look,
                         render::OutputPolicy output, const MenuAssets &media)
    : window_(window) {
    (void)render::configure_native_gl();
    const auto handle = SDL_GL_CreateContext(window);
    if (!handle) fail("could not create the menu's OpenGL context");
    context_ = std::make_unique<Context>(handle);
    if (!SDL_GL_MakeCurrent(window, handle)) fail("could not use the menu's OpenGL context");
    if (std::string missing; !render::gl::load(&missing))
        throw std::runtime_error("the driver has no " + missing);
    (void)SDL_GL_SetSwapInterval(0); // the menu paces itself
    std::optional<render::PinnedWheelTexture> wheel;
    if (std::filesystem::is_regular_file(media.executable_path)) {
        const auto loaded = render::load_pinned_wheel_texture(media.executable_path);
        if (const auto *found = std::get_if<render::PinnedWheelTexture>(&loaded)) wheel = *found;
    }
    drawing_ = std::make_unique<Drawing>(
        hd::Look{look.native, look.wide, look.filtered, output},
        look.art ? hd::ArtChoice{look.cache, look.recipe, look.scale} : hd::ArtChoice{}, media,
        std::move(wheel));
    for (std::size_t i = 0; i < media.tour_pictures.size(); ++i)
        drawing_->store.add(
            tour_art_id + i,
            {tour_picture_width, tour_picture_height, [&media, i](bool large) {
                 if (large)
                     return hd::ArtPicture{hd::PixelFormat::rgba8, 1280U, 960U, 4U,
                                           media.tour->master(i, 4U)};
                 const auto bytes = std::as_bytes(std::span(media.tour_pictures[i]));
                 return hd::ArtPicture{hd::PixelFormat::rgb565, 640U, 480U, 1U,
                                       {bytes.begin(), bytes.end()}};
             }});
    drawing_->player.custom = [this](const hd::Tape::Step &step) { draw(step); };
    add_art(art, media);
}

MenuPicture::~MenuPicture() {
    (void)SDL_GL_MakeCurrent(window_, context_->handle);
    drawing_.reset();
}

render::Viewport MenuPicture::place(render::Extent output) const noexcept {
    return drawing_->stage.place(output, false).at;
}

void MenuPicture::backdrop(const render::FrontendBackdrop &scene) {
    (void)SDL_GL_MakeCurrent(window_, context_->handle);
    hd::Painter::release(drawing_->behind);
    art.backdrop = scene.window.empty() ? nullptr : scene.pixels.data();
    if (scene.window.empty()) return;
    drawing_->behind = drawing_->painter.upload({hd::PixelFormat::rgba8, scene.width, scene.height,
                                                 1, std::as_bytes(scene.window), false});
    drawing_->behind.smooth = true;
}

void MenuPicture::draw(const hd::Tape::Step &step) {
    auto &d = *drawing_;
    const auto &view = d.painter.view();
    switch (step.tag) {
    case hd::MenuArt::rendered_object:
        d.cars.draw(car.model, car.paint, car.degrees, {step.x, step.y, step.width, step.height});
        break;
    case hd::MenuArt::pointer: {
        const bool exact = !view.hard && std::floor(pointer[0]) == step.x &&
                           std::floor(pointer[1]) == step.y;
        d.player.draw_pointer(step, exact ? pointer[0] : step.x, exact ? pointer[1] : step.y);
        break;
    }
    case hd::MenuArt::behind: {
        if (!view.hard || !d.behind.id) break; // already in the window
        // The part of the window that the menu covers.
        const double w = d.behind.width, h = d.behind.height;
        const auto at = place({d.behind.width, d.behind.height});
        d.painter.rectangle(hd::Paint::sprite, &d.behind, view.shown, {1, 1, 1, 1},
                            hd::Layer::open, {at.x / w, at.y / h, at.width / w, at.height / h});
        break;
    }
    default: break;
    }
}

void MenuPicture::present(const render::FrontendCanvas &canvas,
                          const std::optional<std::filesystem::path> &capture) {
    if (!SDL_GL_MakeCurrent(window_, context_->handle)) fail("could not draw the menu");
    render::Extent output;
    if (!SDL_GetWindowSizeInPixels(window_, &output.width, &output.height) || output.empty())
        return; // minimized
    auto &d = *drawing_;
    const auto &look = d.stage.look();
    const auto tape = art.tape(canvas.steps());
    auto screen = d.stage.place(output, false);
    const auto *first = tape.steps.empty() ? nullptr : &tape.steps.front();
    // A film without a menu around it may use the whole window.
    const bool film = first && tape.steps.size() == 1U && first->pixels;
    if (film && look.wide)
        screen = hd::place_screen(output, false, !look.native, look.output.scale,
                                  {first->width, first->height, {}});
    d.stage.show(
        output, screen,
        [&](const hd::Painter::View &view) {
            if (film && look.wide) {
                auto part = view;
                part.shown.x = first->x, part.shown.y = first->y;
                d.painter.view(part);
            }
            d.player.play(tape);
        },
        [&](const hd::Painter::View &window) {
            if (d.behind.id && art.backdrop) {
                d.painter.rectangle(hd::Paint::sprite, &d.behind, window.shown);
                return;
            }
            const auto *scene = look.wide && first && first->art
                                    ? d.store.find(first->art.resource, first->art.frame)
                                    : nullptr;
            if (scene && (screen.at.width < output.width || screen.at.height < output.height))
                d.stage.draw_surroundings(*scene);
        });
    if (capture) save(*capture, output);
    if (!SDL_GL_SwapWindow(window_)) fail("could not show the menu");
}

void MenuPicture::save(const std::filesystem::path &path, render::Extent size) const {
    const auto row = static_cast<std::size_t>(size.width) * 4U;
    std::vector<std::uint8_t> pixels(row * static_cast<std::size_t>(size.height));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, size.width, size.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image{
        SDL_CreateSurfaceFrom(size.width, size.height, SDL_PIXELFORMAT_RGBA32, pixels.data(),
                              static_cast<int>(row)),
        SDL_DestroySurface};
    if (!image || !SDL_FlipSurface(image.get(), SDL_FLIP_VERTICAL) ||
        !SDL_SaveBMP(image.get(), path.string().c_str()))
        fail("could not save the menu picture");
}

} // namespace mcr::app::frontend

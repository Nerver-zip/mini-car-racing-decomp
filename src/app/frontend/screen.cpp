#include "screen.hpp"

#include "diagnostics.hpp"
#include "hd/menu_picture.hpp"

#include "mcr/platform/sdl_monitors.hpp"
#include "mcr/render/native_gl_config.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace mcr::app::frontend {
namespace {

[[noreturn]] void fail(const char *what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

int scaled(int value, float factor) {
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(value) * factor)));
}

} // namespace

Screen::Screen(const DisplaySettings &settings) {
    try {
        open(settings);
    } catch (const std::exception &error) {
        if (settings == DisplaySettings{})
            throw;
        // A saved mode must never keep the game from starting.
        note_ = std::string("The chosen display mode could not be opened (") + error.what() +
                "). A plain window is used instead.";
        open({});
    }
}

Screen::~Screen() = default;

void Screen::enhance(const EnhancedGraphics &look, const MenuAssets &media) {
    if (!look.any()) return;
    try {
        picture_ = std::make_unique<MenuPicture>(window_.get(), look, output_, media);
    } catch (const std::exception &error) {
        std::cerr << "enhanced_menus=off reason=" << error.what() << '\n';
    }
}

void Screen::open(const DisplaySettings &settings) {
    canvas_.reset();
    renderer_.reset();
    window_.reset();
    output_ = settings.output;

    const auto displays = platform::monitors();
    SDL_DisplayID display = SDL_GetPrimaryDisplay();
    auto wanted = settings.resolution;
    if (!displays.ids.empty()) {
        const auto choice = choose_monitor(settings, displays.info);
        display = displays.ids[choice.index];
        const auto &monitor = displays.info[choice.index];
        if (choice.substituted)
            note_ = "The chosen monitor is not connected. Using \"" + monitor.name + "\".";
        if (settings.mode == WindowMode::windowed && !wanted.empty() &&
            !window_fits(wanted, monitor, {})) {
            const auto fitting = largest_fitting_window(monitor, {}, wanted);
            note_ = "A " + format_resolution(wanted) + " window does not fit this monitor. Using " +
                    format_resolution(fitting) + ".";
            wanted = fitting;
        }
    }

    // The race shares this window, so choose its GL/EGL configuration now.
    if (!render::configure_native_gl())
        fail("SDL OpenGL attribute setup failed");
    // A chosen size counts pixels. The default keeps counting points, so it
    // stays as large on a scaled desktop as it always was.
    wanted_ = wanted;
    const float density = platform::display_density(display);
    const auto size = wanted.empty() ? logical_frame
                                     : render::Extent{scaled(wanted.width, 1.0F / density),
                                                      scaled(wanted.height, 1.0F / density)};
    const auto properties = SDL_CreateProperties();
    (void)SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Asphalt Duell");
    (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, size.width);
    (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, size.height);
    // SDL may replace a window during renderer creation when it needs a
    // graphics-API-compatible surface. Create it while hidden, then retain the
    // renderer across race context handoffs to keep the visible native window.
    (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                                static_cast<Sint64>(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                                    SDL_WINDOW_HIDDEN |
                                                    SDL_WINDOW_HIGH_PIXEL_DENSITY));
    // Without any setting the window manager keeps choosing the position.
    if (display && !(settings == DisplaySettings{})) {
        const auto centred = static_cast<Sint64>(SDL_WINDOWPOS_CENTERED_DISPLAY(display));
        (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_X_NUMBER, centred);
        (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, centred);
    }
    window_.reset(SDL_CreateWindowWithProperties(properties));
    SDL_DestroyProperties(properties);
    if (!window_)
        fail("could not create the game window");
    display_ = display;
    borderless_ = settings.mode == WindowMode::borderless;
    // A null mode keeps the desktop's own resolution.
    if (borderless_ && (!SDL_SetWindowFullscreenMode(window_.get(), nullptr) ||
                        !SDL_SetWindowFullscreen(window_.get(), true)))
        fail("could not enter borderless fullscreen");

    // Races draw into this window with OpenGL, so the menus use it as well.
    // SDL would pick Direct3D on Windows: a window that was presented through
    // DXGI's flip model no longer shows what another API draws, and Wine
    // crashes. An SDL_RENDER_DRIVER in the environment still wins.
    (void)SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengl,opengles2,software",
                                  SDL_HINT_DEFAULT);
    renderer_.reset(SDL_CreateRenderer(window_.get(), nullptr));
    if (!renderer_)
        fail("could not create frontend renderer");
    if (!SDL_SetRenderDrawBlendMode(renderer_.get(), SDL_BLENDMODE_BLEND))
        fail("could not enable frontend alpha drawing");
    canvas_.reset(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, render::frontend_width,
                                    render::frontend_height));
    if (!canvas_ ||
        !SDL_SetTextureScaleMode(canvas_.get(), output_.sampling == render::Sampling::linear
                                                    ? SDL_SCALEMODE_LINEAR
                                                    : SDL_SCALEMODE_NEAREST))
        fail("could not create frontend canvas texture");
}

void Screen::show() {
    if (!SDL_ShowWindow(window_.get()))
        fail("could not show frontend window");
    if (wanted_.empty() && !borderless_)
        return;
    (void)SDL_SyncWindow(window_.get());
    if (borderless_) {
        // Without a window manager nothing grants fullscreen: cover the
        // monitor with an undecorated window instead.
        SDL_Rect area{};
        if (!(SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN) &&
            SDL_GetDisplayBounds(display_, &area)) {
            (void)SDL_SetWindowBordered(window_.get(), false);
            (void)SDL_SetWindowPosition(window_.get(), area.x, area.y);
            (void)SDL_SetWindowSize(window_.get(), area.w, area.h);
            (void)SDL_SyncWindow(window_.get());
        }
        return;
    }
    // Fractional scaling is known exactly only once the window is mapped.
    int width{}, height{};
    const float density = SDL_GetWindowPixelDensity(window_.get());
    if (density > 0.0F && SDL_GetWindowSizeInPixels(window_.get(), &width, &height) &&
        (std::abs(width - wanted_.width) > 1 || std::abs(height - wanted_.height) > 1) &&
        !(SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_MAXIMIZED))
        (void)SDL_SetWindowSize(window_.get(), scaled(wanted_.width, 1.0F / density),
                                scaled(wanted_.height, 1.0F / density));
}

render::Viewport Screen::viewport() const noexcept {
    render::Extent size;
    if (!SDL_GetWindowSizeInPixels(window_.get(), &size.width, &size.height))
        return {};
    if (picture_) return picture_->place(size);
    return render::place_picture(logical_frame, size, output_.scale);
}

void Screen::present(const render::FrontendCanvas &canvas,
                     const std::optional<std::filesystem::path> &capture) {
    if (picture_) {
        try {
            picture_->present(canvas, capture);
            if (const auto callback = std::exchange(first_picture_, {})) callback();
            return;
        } catch (const std::exception &error) {
            std::cerr << "enhanced_menus=off reason=" << error.what() << '\n';
            picture_.reset();
        }
    }
    void *pixels{};
    int pitch{};
    if (!SDL_LockTexture(canvas_.get(), nullptr, &pixels, &pitch))
        fail("could not lock frontend canvas");
    std::array<std::uint32_t, render::frontend_width> line;
    auto source = canvas.pixels();
    for (int y = 0; y < render::frontend_height; ++y) {
        const auto row = source.first(line.size());
        std::transform(row.begin(), row.end(), line.begin(), render::frontend_argb8888);
        std::memcpy(static_cast<std::byte *>(pixels) + y * pitch, line.data(), sizeof(line));
        source = source.subspan(line.size());
    }
    SDL_UnlockTexture(canvas_.get());
    const auto view = viewport();
    if (view.empty())
        return; // minimized
    const SDL_FRect target{static_cast<float>(view.x), static_cast<float>(view.y),
                           static_cast<float>(view.width), static_cast<float>(view.height)};
    if (!SDL_SetRenderDrawColor(renderer_.get(), 0, 0, 0, 255) ||
        !SDL_RenderClear(renderer_.get()) ||
        !SDL_RenderTexture(renderer_.get(), canvas_.get(), nullptr, &target))
        fail("could not draw composed frontend screen");
    if (capture)
        capture_rendered_frame(renderer_.get(), *capture);
    if (!SDL_RenderPresent(renderer_.get()))
        fail("could not present native frontend");
    if (const auto callback = std::exchange(first_picture_, {}))
        callback();
}

bool Screen::locate(SDL_Event &event) const noexcept {
    float *x = nullptr, *y = nullptr;
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        x = &event.motion.x;
        y = &event.motion.y;
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
               event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        x = &event.button.x;
        y = &event.button.y;
    } else {
        return false;
    }
    const float density = SDL_GetWindowPixelDensity(window_.get());
    const auto point = render::to_logical(viewport(), logical_frame, *x * density, *y * density);
    *x = point.x;
    *y = point.y;
    if (picture_) picture_->pointer = {point.x, point.y};
    return point.inside;
}

std::string Screen::placement() const {
    int width{}, height{};
    (void)SDL_GetWindowSizeInPixels(window_.get(), &width, &height);
    const auto view = viewport();
    const auto display = SDL_GetDisplayForWindow(window_.get());
    const char *name = SDL_GetDisplayName(display);
    std::ostringstream out;
    out << "mode="
        << (borderless_ || (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN)
                ? "borderless"
                : "windowed")
        << " window=" << width << 'x' << height << " picture=" << view.x << ',' << view.y << ','
        << view.width << ',' << view.height
        << " density=" << SDL_GetWindowPixelDensity(window_.get())
        << " driver=" << SDL_GetCurrentVideoDriver() << " monitor=" << (name ? name : "unknown");
    return out.str();
}

} // namespace mcr::app::frontend

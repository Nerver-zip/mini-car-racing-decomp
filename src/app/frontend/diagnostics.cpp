#include "diagnostics.hpp"

#include "mcr/app/frontend_controls.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace mcr::app::frontend {

namespace {

bool SDLCALL watch_window(void *, SDL_Event *event) {
    if (event->type >= SDL_EVENT_WINDOW_FIRST && event->type <= SDL_EVENT_WINDOW_LAST) {
        // An SDL watch can run off the UI thread. Only read the event.
        const auto &w = event->window;
        std::fprintf(stderr, "window_event sdl_id=%u type=%u data=%d,%d\n",
                     w.windowID, w.type, w.data1, w.data2);
    }
    return true;
}

// Diagnostic only: MCR_FRONTEND_POST_RACE opens a post-race screen with a
// table transcribed from an original capture, so its composition can be
// compared independently of the normal race and settlement paths.
// "screen=...;race=N;qualifying=N;outcome=...;rows=name,kills,accidents,
// extras,rank,total,points,emblem|..."
void apply_post_race_diagnostic(const char *spec, FrontendNavigationState &state) {
    const auto split = [](const std::string &text, char separator) {
        std::vector<std::string> parts;
        std::size_t begin = 0U;
        for (std::size_t end; (end = text.find(separator, begin)) != std::string::npos;
             begin = end + 1U)
            parts.push_back(text.substr(begin, end - begin));
        parts.push_back(text.substr(begin));
        return parts;
    };
    for (const auto &field : split(spec, ';')) {
        const auto equals = field.find('=');
        const auto key = field.substr(0U, equals);
        const auto value = equals == std::string::npos ? std::string{} : field.substr(equals + 1U);
        if (key == "screen") {
            if (value == "race_results")
                state.screen = FrontendScreen::race_results;
            else if (value == "overall_rating")
                state.screen = FrontendScreen::overall_rating;
            else if (value == "not_qualified")
                state.screen = FrontendScreen::not_qualified;
            else if (value == "new_league")
                state.screen = FrontendScreen::new_league;
            else if (value == "championship_pause")
                state.screen = FrontendScreen::championship_pause;
            else
                throw std::runtime_error("unknown post-race screen");
        } else if (key == "race") {
            state.post_race.race = static_cast<std::uint8_t>(std::stoi(value));
        } else if (key == "qualifying") {
            state.post_race.qualifying_places = static_cast<std::uint8_t>(std::stoi(value));
        } else if (key == "outcome") {
            state.post_race.outcome = value == "not_qualified" ? PostRaceOutcome::not_qualified
                                      : value == "new_league"  ? PostRaceOutcome::new_league
                                      : value == "winner"      ? PostRaceOutcome::winner
                                                               : PostRaceOutcome::none;
            state.post_race.ending_playbacks = state.post_race.outcome == PostRaceOutcome::winner ? 1U : 0U;
        } else if (key == "rows") {
            for (const auto &row : split(value, '|')) {
                const auto cells = split(row, ',');
                if (cells.size() != 8U) throw std::runtime_error("post-race row needs 8 cells");
                state.post_race.rows.push_back({cells[0], std::stoi(cells[1]), std::stoi(cells[2]),
                                                std::stoi(cells[3]), std::stoi(cells[4]),
                                                std::stoi(cells[5]), std::stoi(cells[6]),
                                                static_cast<std::uint8_t>(std::stoi(cells[7]))});
            }
        }
    }
}

// Diagnostic only: MCR_FRONTEND_NETWORK_PANEL opens template 0x85 or 0x8A
// with a roster transcribed from an original capture (no network race exists).
// "screen=race|status;client=0|1;surrendered=0|1;rows=name,status|..."
void apply_network_panel_diagnostic(const std::string &spec, FrontendNavigationState &state) {
    state.screen = FrontendScreen::network_race_panel;
    state.network_session = true;
    std::istringstream fields(spec);
    for (std::string field; std::getline(fields, field, ';');) {
        const auto equals = field.find('=');
        const auto key = field.substr(0U, equals);
        const auto value = equals == std::string::npos ? std::string{} : field.substr(equals + 1U);
        if (key == "screen" && value == "status") {
            state.screen = FrontendScreen::network_status_panel;
        } else if (key == "client") {
            state.network_panel.client = value == "1";
        } else if (key == "surrendered") {
            state.network_panel.surrendered = value == "1";
        } else if (key == "rows") {
            std::istringstream rows(value);
            for (std::string row; std::getline(rows, row, '|');) {
                const auto comma = row.find(',');
                if (comma == std::string::npos || state.network_panel.rows.size() >= 8U)
                    throw std::runtime_error("network panel row is invalid");
                state.network_panel.rows.push_back({row.substr(0U, comma), row.substr(comma + 1U)});
            }
        }
    }
}

} // namespace

WindowTrace::WindowTrace() {
    if (std::getenv("MCR_WINDOW_TRACE")) active_ = SDL_AddEventWatch(watch_window, nullptr);
}

WindowTrace::~WindowTrace() {
    if (active_) SDL_RemoveEventWatch(watch_window, nullptr);
}

void WindowTrace::log(SDL_Window *window, const char *phase) const {
    if (!active_) return;
    const auto properties = SDL_GetWindowProperties(window);
    const auto x11 = SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    const auto surface = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
    const auto toplevel = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_XDG_TOPLEVEL_POINTER, nullptr);
    auto *renderer = SDL_GetRenderer(window);
    const auto *renderer_name = renderer ? SDL_GetRendererName(renderer) : nullptr;
    int x{}, y{}, width{}, height{};
    SDL_GetWindowPosition(window, &x, &y);
    SDL_GetWindowSize(window, &width, &height);
    std::cerr << "window_trace phase=" << phase << " sdl_id=" << SDL_GetWindowID(window)
              << " x11_window=" << x11 << " wayland_surface=" << surface
              << " wayland_toplevel=" << toplevel << " driver=" << SDL_GetCurrentVideoDriver()
              << " renderer=" << (renderer_name ? renderer_name : "none")
              << " renderer_instance=" << renderer
              << " display=" << SDL_GetDisplayForWindow(window) << " pos=" << x << ',' << y
              << " size=" << width << 'x' << height << " flags=" << SDL_GetWindowFlags(window) << '\n';
}

void configure_diagnostics(FrontendNavigationState &state) {
    if (const char *diagnostic = std::getenv("MCR_FRONTEND_POST_RACE"))
        apply_post_race_diagnostic(diagnostic, state);
    if (const char *diagnostic = std::getenv("MCR_FRONTEND_NETWORK_PANEL"))
        apply_network_panel_diagnostic(diagnostic, state);
}

void log_screen(const FrontendNavigationState &state) {
    if (const char *log_path = std::getenv("MCR_FRONTEND_STATE_LOG");
        log_path != nullptr && *log_path != '\0') {
        std::ofstream log(log_path, std::ios::app);
        if (!log) throw std::runtime_error("could not open frontend state log");
        log << frontend_screen_name(state.screen) << ' '
            << static_cast<unsigned>(frontend_active_driver_slot(state)) << ' '
            << static_cast<unsigned>(state.selected_vehicle)
            << ' '
            // The Fun selector reports its track in this column.
            << static_cast<unsigned>(frontend_fun_course_selector(state) ? state.selected_fun_track
                                                                         : state.selected_course)
            << ' ' << static_cast<unsigned>(state.single_player_choice) << ' '
            << static_cast<unsigned>(state.player_emblems[state.local_turn]) << '\n';
        if (!log) throw std::runtime_error("could not write frontend state log");
    }
}
// MCR_FRONTEND_GARAGE_FRAMES: "control:counter,...", or "@path" naming a file
// with such a list that is read again for every redraw, so that a QA scenario
// can change the counters between its captures.
[[nodiscard]] GarageFrames fixed_garage_frames(std::string_view value) {
    if (!value.starts_with('@')) return parse_garage_frames(value);
    std::ifstream file{std::string(value.substr(1))};
    if (!file) throw std::runtime_error("could not open garage frame file");
    std::string list;
    std::getline(file, list);
    return parse_garage_frames(list);
}

[[nodiscard]] double fixed_vehicle_angle(std::string_view list, std::size_t model, unsigned paint,
                                         double fallback) {
    while (!list.empty()) {
        const auto comma = list.find(',');
        const std::string entry{list.substr(0, comma)};
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
        char *end = nullptr;
        const long row = std::strtol(entry.c_str(), &end, 10);
        if (row < 0 || static_cast<std::size_t>(row) != model) continue;
        // "model/paint:degrees" applies to one paint only.
        if (*end == '/' && std::strtol(end + 1, &end, 10) != static_cast<long>(paint)) continue;
        if (*end != ':') continue;
        const long degrees = std::strtol(end + 1, &end, 10);
        if (*end == '\0' && degrees >= 0 && degrees < 360) return static_cast<double>(degrees);
    }
    return fallback;
}

void capture_rendered_frame(SDL_Renderer *renderer, const std::filesystem::path &path) {
    SDL_Surface *surface = SDL_RenderReadPixels(renderer, nullptr);
    if (surface == nullptr) {
        throw std::runtime_error("could not capture frontend render: " +
                                 std::string(SDL_GetError()));
    }
    const bool saved = SDL_SaveBMP(surface, path.string().c_str());
    SDL_DestroySurface(surface);
    if (!saved) {
        throw std::runtime_error("could not save frontend capture: " + path.string() + ": " +
                                 SDL_GetError());
    }
}

} // namespace mcr::app::frontend

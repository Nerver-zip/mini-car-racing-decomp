#include "diagnostics.hpp"
#include "hd/menu_picture.hpp"
#include "menu.hpp"

#include "mcr/app/experimental_league.hpp"
#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/mode_menu.hpp"
#include "mcr/app/stats_view.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace mcr::app::frontend {

namespace {

[[nodiscard]] bool is_modal(const FrontendNavigationState &state) noexcept {
    switch (state.screen) {
    case FrontendScreen::exit_confirmation:
    case FrontendScreen::savegame_lost_confirmation:
    case FrontendScreen::binding_cancel_confirmation:
    case FrontendScreen::driver_delete_confirmation:
    case FrontendScreen::first_run_driver_prompt:
    case FrontendScreen::time_trial_pause:
    case FrontendScreen::network_notice:
    case FrontendScreen::unsupported_mode_notice: return true;
    default:
        return ((state.screen == FrontendScreen::championship_garage ||
                 state.screen == FrontendScreen::vehicle_selector ||
                 state.screen == FrontendScreen::championship_car_selector) &&
                state.funds_dialog_open) ||
               (state.screen == FrontendScreen::multiplayer_entry &&
                state.multiplayer_error != MultiplayerError::none) ||
               state.stats.take_over;
    }
}

// The state whose screen stays visible behind a modal box.
[[nodiscard]] FrontendNavigationState underlying_state(const FrontendNavigationState &state) {
    auto under = state;
    switch (state.screen) {
    case FrontendScreen::exit_confirmation:
    case FrontendScreen::binding_cancel_confirmation:
        under.screen = state.confirmation_return;
        break;
    case FrontendScreen::savegame_lost_confirmation:
        under.screen = FrontendScreen::single_player_setup;
        break;
    case FrontendScreen::driver_delete_confirmation: under.screen = FrontendScreen::drivers; break;
    case FrontendScreen::first_run_driver_prompt:
        under.screen = FrontendScreen::drivers;
        under.drivers_row = 0xffU; // No row is highlighted.
        break;
    case FrontendScreen::network_notice:
    case FrontendScreen::unsupported_mode_notice: under.screen = state.notice_return; break;
    default:
        under.funds_dialog_open = false;
        under.multiplayer_error = MultiplayerError::none;
        under.stats.take_over = false;
        break;
    }
    return under;
}

[[nodiscard]] std::size_t scene_index_for_screen(const FrontendNavigationState &state) noexcept {
    switch (state.screen) {
    case FrontendScreen::main_menu: return 0U;
    case FrontendScreen::about: return 1U;
    case FrontendScreen::drivers:
    case FrontendScreen::driver_name_editor:
    case FrontendScreen::driver_configuration:
    case FrontendScreen::driver_delete_confirmation:
    case FrontendScreen::binding_cancel_confirmation:
    case FrontendScreen::first_run_driver_prompt:
    case FrontendScreen::first_run_name_editor:
    case FrontendScreen::first_run_driver_configuration: return 2U;
    case FrontendScreen::driver_picker:
    case FrontendScreen::stats_drivers:
    case FrontendScreen::options:
    case FrontendScreen::championship_options_menu:
    case FrontendScreen::championship_options:
    case FrontendScreen::versus_options:
    case FrontendScreen::fun_options: return 3U;
    case FrontendScreen::multiplayer_entry:
    case FrontendScreen::network_sessions: return 4U;
    case FrontendScreen::network_lobby: return 21U; // DAT 147.
    case FrontendScreen::network_status_panel:
        return 22U; // DAT 150.
    case FrontendScreen::single_player_setup: return frontend_mode_menu(state) ? 3U : 5U;
    case FrontendScreen::split_screen: return 6U;
    case FrontendScreen::course_selector: return 7U;
    case FrontendScreen::championship_menu: return 8U;
    case FrontendScreen::vehicle_selector:
    case FrontendScreen::championship_car_selector: return 9U;
    case FrontendScreen::championship_garage:
        return state.loadout.model == 0U || state.loadout.model > 7U ? 10U
                                                                     : 11U + state.loadout.model;
    case FrontendScreen::stats:
    case FrontendScreen::race_results:
    case FrontendScreen::overall_rating: return 11U; // DAT 151.
    case FrontendScreen::not_qualified: return 19U;  // DAT 157.
    case FrontendScreen::new_league: return 20U;     // DAT 154.
    default: return 3U; // Remaining screens have not been matched to a resource.
    }
}

} // namespace

FrontendScreen Menu::visible_screen() const {
    return is_modal(state) ? underlying_state(state).screen : state.screen;
}

// Credits elapsed ticks to the control focused until now.
bool Menu::advance_garage() {
    std::optional<std::size_t> control;
    if (state.screen == FrontendScreen::championship_garage && !state.funds_dialog_open &&
        focused >= 0) {
        const auto controls = frontend_controls(state);
        if (static_cast<std::size_t>(focused) < controls.size()) {
            const auto &bounds = controls[static_cast<std::size_t>(focused)].bounds;
            control = garage_animated_control(bounds.x, bounds.y);
        }
    }
    return garage_animation.advance(control, SDL_GetTicks() / garage_tick_ms) && garage_live;
}

unsigned Menu::pointer_frame() const {
    return fixed_pointer_frame.value_or(
        static_cast<unsigned>(SDL_GetTicks() / render::frontend_pointer_frame_ms));
}

void Menu::present_with_pointer(const std::optional<std::filesystem::path> &capture) {
    const bool in_capture = pointer_qa != nullptr;
    if (capture && !in_capture)
        screen.present(canvas, capture);
    if (!mouse) {
        if (!capture || in_capture)
            screen.present(canvas, capture);
        return;
    }
    render::FrontendCanvas topped = canvas;
    render::draw_frontend_pointer(topped, media.pointer, mouse->first, mouse->second,
                                  pointer_frame());
    screen.present(topped,
                   in_capture ? capture : std::nullopt);
}

void Menu::update_focus() {
    const std::pair view{state.screen, frontend_box_open(state)};
    if (last_view == view) return;
    if (controller_pointer) {
        mouse.reset();
        controller_pointer = false;
    }
    cancel_presses();
    state.combo_highlight.reset();
    if (last_view && last_view->first != state.screen &&
        (last_view->first == FrontendScreen::main_menu ||
         last_view->first == FrontendScreen::drivers))
        parent_focus[last_view->first] = focused;
    const bool was_modal =
        last_view &&
        (last_view->second || last_view->first == FrontendScreen::driver_delete_confirmation);
    // A box keeps the focus of the screen it was opened over.
    if (is_modal(state) && !was_modal) underlying_focus = focused;
    // Both startup and returning after an empty driver name
    // show the prompt over the Drivers panel with "Done!" focused.
    if (state.startup_driver_prompt ||
        (state.screen == FrontendScreen::first_run_driver_prompt && last_view &&
         (last_view->first == FrontendScreen::first_run_driver_configuration ||
          last_view->first == FrontendScreen::binding_cancel_confirmation))) {
        const auto under = frontend_controls(underlying_state(state));
        for (std::size_t i = 0U; i < under.size(); ++i)
            if (under[i].label == "Done!") underlying_focus = static_cast<int>(i);
    }
    const auto controls = frontend_controls(state);
    if (last_view && state.screen != last_view->first) {
        if (last_view->first == FrontendScreen::driver_configuration)
            configuration_focus = focused;
        else if (last_view->first == FrontendScreen::first_run_driver_configuration)
            first_run_configuration_focus = focused;
    }
    focused = frontend_default_focus(state, controls);
    // Reopening Controls or a first-run configuration retains the
    // last button of that configuration (observed separately).
    if (last_view && state.screen == FrontendScreen::driver_configuration &&
        (last_view->first == FrontendScreen::drivers ||
         last_view->first == FrontendScreen::driver_name_editor) &&
        configuration_focus >= 0 && configuration_focus < static_cast<int>(controls.size()))
        focused = configuration_focus;
    if (last_view && state.screen == FrontendScreen::first_run_driver_configuration &&
        last_view->first == FrontendScreen::first_run_name_editor &&
        first_run_configuration_focus >= 0 &&
        first_run_configuration_focus < static_cast<int>(controls.size()))
        focused = first_run_configuration_focus;
    // Closing "Not enough money!", or "No" to the exit box,
    // restores the earlier focus.
    if (last_view &&
        ((last_view->second && !frontend_box_open(state) && last_view->first == state.screen) ||
         frontend_restores_box_focus(last_view->first, state.screen)))
        focused = underlying_focus;
    if (last_view && frontend_restores_focus(state.screen, last_view->first) &&
        parent_focus.contains(state.screen))
        focused = parent_focus.at(state.screen);
    const bool game_menu = state.screen == FrontendScreen::championship_menu ||
                           state.screen == FrontendScreen::tour_map ||
                           state.screen == FrontendScreen::tour_league;
    if (game_menu && last_view && menu_focus &&
        (last_view->first == FrontendScreen::championship_garage ||
         last_view->first == FrontendScreen::championship_car_selector ||
         last_view->first == FrontendScreen::championship_options_menu ||
         last_view->first == FrontendScreen::driver_configuration ||
         last_view->first == FrontendScreen::binding_cancel_confirmation)) {
        for (std::size_t i = 0U; i < controls.size(); ++i) {
            if (controls[i].action == *menu_focus) focused = static_cast<int>(i);
        }
    }
    if (!last_view || last_view->first != state.screen) {
        preview_epoch = std::chrono::steady_clock::now();
    }
    last_view = view;
    hovered = -1;
    garage_hover = -1;
    persist();
}

void Menu::update_vehicle(std::uint8_t model, std::uint8_t paint) {
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - preview_epoch)
                             .count();
    double angle = 90.0 + 2.0 * static_cast<double>(elapsed / 50);
    // Deterministic diagnostic checkpoint, "model:degrees,...".
    if (const char *fixed = std::getenv("MCR_FRONTEND_VEHICLE_ANGLES")) {
        angle = fixed_vehicle_angle(fixed, model, paint, angle);
    }
    if (auto *picture = screen.enhanced()) {
        picture->car = {model, paint, angle};
        return;
    }
    if (!vehicle_preview) {
        vehicle_preview = std::make_unique<NativeVehiclePreview>(media.dat_path, media.executable_path);
    }
    vehicle_pixels = vehicle_preview->frame(model, paint, angle);
}

// The picture of the whole map, with a light that runs along the road from the
// start in the direction of the race.
void Menu::update_experimental_course(const ExperimentalLeague &league, std::size_t index) {
    constexpr int width = experimental_picture_width, height = experimental_picture_height;
    const auto &track = league.tracks.at(index);
    const auto now = std::chrono::steady_clock::now();
    if (experimental_shown != index || experimental_picture.empty() ||
        preview_restarts != state.course_preview_restarts) {
        if (experimental_shown != index)
            experimental_picture = read_experimental_picture(track.picture);
        if (experimental_picture.empty())
            experimental_picture.assign(static_cast<std::size_t>(width * height), 0U);
        experimental_shown = index;
        preview_restarts = state.course_preview_restarts;
        preview_epoch = now;
    }
    auto pixels = experimental_picture;
    const auto elapsed = std::chrono::duration<float>(now - preview_epoch).count();
    constexpr float seconds = 5.0F, tail = 0.16F;
    const float head = std::fmod(elapsed / seconds, 1.0F + tail);
    const auto count = track.route.size();
    for (std::size_t i = 0; i < count; ++i) {
        const float behind = head - static_cast<float>(i) / static_cast<float>(count);
        if (behind < 0.0F || behind > tail) continue;
        const float strength = 1.0F - behind / tail;
        const float cx = track.route[i].first * width, cy = track.route[i].second * height;
        const float radius = 3.0F + 4.0F * strength;
        for (int y = static_cast<int>(cy - radius); y <= static_cast<int>(cy + radius); ++y)
            for (int x = static_cast<int>(cx - radius * 1.4F);
                 x <= static_cast<int>(cx + radius * 1.4F); ++x) {
                if (x < 0 || y < 0 || x >= width || y >= height) continue;
                const float dx = (static_cast<float>(x) - cx) / 1.4F,
                            dy = static_cast<float>(y) - cy;
                const float near = 1.0F - (dx * dx + dy * dy) / (radius * radius);
                if (near <= 0.0F) continue;
                auto &pixel =
                    pixels[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)];
                pixel = render::frontend_course_pixel_rgb565(
                    pixel, 0xffe8U,
                    static_cast<unsigned>(128.0F * strength * std::min(1.0F, 1.5F * near)));
            }
    }
    // The canvas has a quarter of the size.
    course_preview_pixels.resize(256U * 128U);
    for (std::size_t y = 0; y < 128U; ++y)
        for (std::size_t x = 0; x < 256U; ++x) {
            unsigned r = 0, g = 0, b = 0;
            for (std::size_t i = 0; i < 16U; ++i) {
                const unsigned c = pixels[(y * 4U + i / 4U) * width + x * 4U + i % 4U];
                r += c >> 11U, g += c >> 5U & 63U, b += c & 31U;
            }
            course_preview_pixels[y * 256U + x] = static_cast<std::uint16_t>(
                (r + 8U) / 16U << 11U | (g + 8U) / 16U << 5U | (b + 8U) / 16U);
        }
    if (auto *picture = screen.enhanced())
        picture->art.preview = {course_preview_pixels.data(),
                                {},
                                {},
                                0.0F,
                                false,
                                std::make_shared<const hd::Tape::Pixels>(
                                    hd::Tape::Pixels{width, height, std::move(pixels)}),
                                {}};
}

void Menu::update_course(const FrontendNavigationState &visible) {
    if (const auto *league = frontend_experimental_league(visible);
        league && visible.screen == FrontendScreen::course_selector) {
        update_experimental_course(
            *league, std::min<std::size_t>(visible.experimental.track, league->tracks.size() - 1U));
        return;
    }
    const std::size_t preview_index =
        visible.screen == FrontendScreen::course_selector && frontend_fun_course_selector(visible)
            ? render::frontend_league_course_count + visible.selected_fun_track
            : visible.selected_course;
    const bool stats = visible.screen == FrontendScreen::stats &&
                       (visible.stats.page == StatsPage::tracks || visible.stats.page == StatsPage::arenas);
    const std::size_t stats_course = visible.stats.course;
    const bool tour = visible.screen == FrontendScreen::tour_league;
    const bool championship_menu = visible.screen == FrontendScreen::championship_menu || tour;
    constexpr std::size_t league_races = 5;
    const auto tour_course = [&]() -> std::size_t {
        const auto sign = state.screen == visible.screen ? described_sign() : std::nullopt;
        const auto *world = find(*visible.tour.content,
                                 {visible.tour.world.league, sign.value_or(visible.tour.world.world)});
        return world ? world->course : 0U;
    };
    const std::size_t shown_preview =
        stats ? visible.stats.page == StatsPage::arenas
                    ? render::frontend_league_course_count + visible.stats.arena
                    : render::frontend_championship_preview(stats_course / league_races,
                                                            stats_course % league_races)
        : !championship_menu ? preview_index
        : tour ? render::frontend_championship_preview(tour_course() / league_races,
                                                       tour_course() % league_races)
               : render::frontend_championship_preview(visible.championship_league,
                                                       visible.championship_race);
    if ((visible.screen == FrontendScreen::course_selector || championship_menu || stats) &&
        shown_preview < media.course_sprites.size()) {
        if (preview_course != shown_preview ||
            preview_restarts != visible.course_preview_restarts) {
            preview_course = shown_preview;
            preview_restarts = visible.course_preview_restarts;
            preview_epoch = std::chrono::steady_clock::now();
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - preview_epoch)
                                 .count();
        const auto ticks = static_cast<unsigned>(elapsed / 50);
        unsigned phase = (ticks * 2U) & 255U;
        bool reverse = ((ticks / 128U) % 2U) == 0U;
        // Deterministic diagnostic checkpoint for phase-aligned comparisons.
        if (const char *fixed = std::getenv("MCR_FRONTEND_PREVIEW_PHASE")) {
            char *end = nullptr;
            const long parsed = std::strtol(fixed, &end, 10);
            if (end != fixed && *end == '\0' && parsed >= 0 && parsed <= 255) {
                phase = static_cast<unsigned>(parsed);
                reverse = true;
            }
        }
        if (tour) {
            update_tour_course(visible.tour.content->leagues[visible.tour.world.league].picture,
                               shown_preview, phase, reverse);
            return;
        }
        auto pixels =
            media.course_backgrounds[render::frontend_course_background_id(shown_preview) - 103U]
                .rgb565;
        render::overlay_frontend_course_sprite(pixels, media.course_sprites[shown_preview], phase,
                                               reverse);
        course_preview_pixels.assign(pixels.begin(), pixels.end());
        if (auto *picture = screen.enhanced())
            picture->art.preview = {
                course_preview_pixels.data(),
                {static_cast<std::uint16_t>(render::frontend_course_background_id(shown_preview)), 0},
                {static_cast<std::uint16_t>(render::frontend_course_sprite_id(shown_preview)), 0},
                (static_cast<float>(phase) + 0.5F) / 255.0F,
                reverse, nullptr, {}};
    }
}

// Every mode has one of the pictures that the menus show anyway.
void Menu::update_modes(const FrontendNavigationState &visible,
                        FrontendComposeAssets &assets) const {
    const auto show = [&](render::FrontendRect part, std::span<const std::uint16_t> picture) {
        assets.mode_picture = picture;
        assets.mode_picture_part = part;
    };
    constexpr int width = mode_picture.width, height = mode_picture.height;
    assets.course_page = media.scenes[7].rgb565; // DAT 148
    switch (frontend_mode(visible)) {
    case SinglePlayerMode::tour:
        // The Earth and the Moon, else the sunset of a new league (DAT 154).
        if (media.tour_pictures.empty()) show({150, 90, width, height}, media.scenes[20].rgb565);
        else show({8, 12, width, height}, media.tour_pictures[0]);
        break;
    // A car on its own (DAT 142), and the full grid (DAT 150).
    case SinglePlayerMode::time_trial:
        show({140, 150, width, height}, media.scenes[2].rgb565);
        break;
    default: show({70, 158, width, height}, media.scenes[22].rgb565); break;
    }
}

void Menu::draw_slide(const FrontendComposeAssets &assets,
                      const std::vector<FrontendControl> &controls) {
    slide_pending = false;
    if (const int width = frontend_panel_width(state.screen)) {
        render::FrontendCanvas frame;
        render::FrontendCanvas panel;
        frame.record(screen.records());
        panel.record(screen.records());
        compose_frontend_slide_panel(panel, assets, state,
                                     frontend_widgets(state, controls, focused));
        for (int step = 0; step <= 10; ++step) {
            compose_frontend_slide_frame(frame, panel, assets.scene, width, step);
            // QA: "<screen>-<step>.bmp" per slide frame.
            std::optional<std::filesystem::path> step_path;
            if (const char *dir = std::getenv("MCR_FRONTEND_SLIDE_DIR"))
                step_path =
                    std::filesystem::path(dir) / (std::string(frontend_screen_name(state.screen)) +
                                                  "-" + std::to_string(step) + ".bmp");
            screen.present(frame, step_path);
            // Inferred 60 Hz pacing: the original has no timer here
            // and waits for one DirectDraw flip per step.
            SDL_Delay(16);
        }
    }
}

void Menu::draw() {
    canvas.record(screen.records());
    update_focus();
    update_stinger();
    auto visible = is_modal(state) ? underlying_state(state) : state;
    if (visible.lan.live && (visible.screen == FrontendScreen::network_status_panel ||
                             visible.screen == FrontendScreen::network_race_panel)) {
        static const auto table = render::load_pinned_cpu_names(media.executable_path);
        const auto *names = std::get_if<render::PinnedCpuNames>(&table);
        races.network_opponents(visible.network_panel, names ? std::span<const std::string>(*names)
                                                             : std::span<const std::string>{});
    }
    bool showing_vehicle = visible.screen == FrontendScreen::vehicle_selector ||
                           visible.screen == FrontendScreen::championship_car_selector;
    if (showing_vehicle)
        update_vehicle(visible.selected_vehicle, visible.player_emblems[visible.local_turn]);
    if (const auto car = stats_vehicle(visible)) {
        showing_vehicle = true;
        // Drawn in the driver's own paint.
        const auto paint = visible.driver_emblems.at(visible.stats.driver);
        update_vehicle(*car, paint < frontend_emblem_count ? paint : frontend_default_emblem);
    }
    update_course(visible);

    const bool needs_text = state.lan.typing ||
                            state.screen == FrontendScreen::driver_name_editor ||
                            state.screen == FrontendScreen::first_run_name_editor;
    if (needs_text && !text_input_active) {
        (void)SDL_StartTextInput(window);
        text_input_active = true;
    } else if (!needs_text && text_input_active) {
        (void)SDL_StopTextInput(window);
        text_input_active = false;
    }
    const auto controls = frontend_controls(state);
    if (controls.empty())
        focused = -1;
    else if (focused >= static_cast<int>(controls.size())) {
        focused = static_cast<int>(controls.size() - 1U);
    }
    std::optional<std::filesystem::path> capture_path;
    if (capture_sequence) {
        capture_path = std::filesystem::path(capture_sequence_env) /
                       ("frontend-" + std::to_string(capture_sequence_index++) + ".bmp");
    } else if (capture_requested) {
        capture_path = capture_env;
    }
    auto assets = media.art.assets();
    assets.scene = media.scenes[scene_index_for_screen(visible)].rgb565;
    if (visible.screen == FrontendScreen::tour_map ||
        visible.screen == FrontendScreen::tour_league ||
        visible.screen == FrontendScreen::tour_result ||
        visible.screen == FrontendScreen::tour_league_completed)
        update_tour(visible, assets, capture_sequence || capture_requested);
    if (visible.screen == FrontendScreen::single_player_setup && frontend_mode_menu(visible))
        update_modes(visible, assets);
    if (visible.screen == FrontendScreen::network_race_panel && !race_background.empty())
        assets.scene = race_background;
    assets.course_preview = course_preview_pixels;
    if (showing_vehicle) {
        assets.vehicle_preview = vehicle_pixels;
        assets.vehicle_preview_width = NativeVehiclePreview::width;
        assets.vehicle_preview_height = NativeVehiclePreview::height;
    }
    assets.font = &media.font;
    assets.small_font = media.small_font ? &*media.small_font : &media.font;
    // The hint toggles every twelfth 50 ms tick (VA 0x4304a0).
    // Captures keep it visible.
    if (!capture_sequence && !capture_requested)
        assets.emblem_hint_visible = (SDL_GetTicks() / 600U) % 2U != 0U;
    if (garage_live)
        assets.garage_frames = garage_animation.frames;
    else if (garage_qa)
        assets.garage_frames = fixed_garage_frames(garage_qa);
    // Another line of text every six seconds. Captures keep the first one.
    if (!capture_sequence && !capture_requested) assets.stats_fact = SDL_GetTicks() / 6000U;
    if (state.screen == FrontendScreen::time_trial_pause) {
        compose_frontend_screen(canvas, assets, visible, {});
    } else {
        const auto under_controls = frontend_controls(visible);
        const auto widgets = frontend_widgets(
            visible, under_controls, is_modal(state) ? underlying_focus : focused,
            is_modal(state)      ? -1
            : mouse_over_pressed ? mouse_pressed
            // Enter held on an arrow shows its pressed art; push
            // buttons keep the focused art (observed).
            : enter_pressed >= 0 && enter_pressed < static_cast<int>(under_controls.size()) &&
                    under_controls[static_cast<std::size_t>(enter_pressed)].kind ==
                        FrontendWidgetKind::arrow
                ? enter_pressed
                : -1);
        compose_frontend_screen(canvas, assets, visible, widgets);
    }
    if (is_modal(state)) {
        const bool valid = focused >= 0 && focused < static_cast<int>(controls.size());
        compose_frontend_modal(
            canvas, assets, state,
            valid ? std::string_view(controls[static_cast<std::size_t>(focused)].label)
                  : std::string_view{},
            valid && mouse_over_pressed && mouse_pressed >= 0 &&
                    mouse_pressed < static_cast<int>(controls.size())
                ? std::string_view(controls[static_cast<std::size_t>(mouse_pressed)].label)
                : std::string_view{});
    }
    if (slide_pending) draw_slide(assets, controls);
    present_with_pointer(capture_path);
    log_screen(state);
    if (state.lan.live || state.screen == FrontendScreen::network_notice)
        network.trace(state, "present");
    capture_requested = false;
}

} // namespace mcr::app::frontend

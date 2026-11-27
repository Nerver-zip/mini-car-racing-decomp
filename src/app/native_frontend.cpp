#include "mcr/app/native_frontend.hpp"

#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/native_race_viewer.hpp"
#include "mcr/app/native_vehicle_preview.hpp"
#include "mcr/audio/audio_clip.hpp"
#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/asphalt_duell_msd.hpp"
#include "mcr/formats/asphalt_duell_msd_decoder.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/platform/sdl_audio_backend.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/frontend_skin.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace mcr::app {
namespace {

constexpr int logical_width = 640;
constexpr int logical_height = 480;
constexpr std::array<std::size_t, 12U> scene_resource_ids{
    140U, 141U, 142U, 143U, 144U, 145U, 146U, 148U, 149U, 152U, 182U, 151U};

struct UiControl {
    std::string label;
    SDL_FRect bounds{};
    FrontendAction action{FrontendAction::close_panel};
    bool enabled{true};
    std::optional<FrontendAction> selection_action;
    std::optional<std::size_t> binding_index;
};

[[nodiscard]] std::string_view screen_name(FrontendScreen screen) noexcept {
    switch (screen) {
#define MCR_FRONTEND_SCREEN(name) case FrontendScreen::name: return #name
    MCR_FRONTEND_SCREEN(main_menu); MCR_FRONTEND_SCREEN(drivers);
    MCR_FRONTEND_SCREEN(options); MCR_FRONTEND_SCREEN(about);
    MCR_FRONTEND_SCREEN(multiplayer_entry); MCR_FRONTEND_SCREEN(split_screen);
    MCR_FRONTEND_SCREEN(driver_picker); MCR_FRONTEND_SCREEN(single_player_setup);
    MCR_FRONTEND_SCREEN(championship_options); MCR_FRONTEND_SCREEN(vehicle_selector);
    MCR_FRONTEND_SCREEN(course_selector); MCR_FRONTEND_SCREEN(exit_confirmation);
    MCR_FRONTEND_SCREEN(driver_name_editor); MCR_FRONTEND_SCREEN(driver_configuration);
    MCR_FRONTEND_SCREEN(driver_delete_confirmation); MCR_FRONTEND_SCREEN(first_run_driver_prompt);
    MCR_FRONTEND_SCREEN(first_run_name_editor); MCR_FRONTEND_SCREEN(first_run_driver_configuration);
    MCR_FRONTEND_SCREEN(championship_menu); MCR_FRONTEND_SCREEN(championship_garage);
    MCR_FRONTEND_SCREEN(championship_car_selector); MCR_FRONTEND_SCREEN(championship_options_menu);
    MCR_FRONTEND_SCREEN(championship_race); MCR_FRONTEND_SCREEN(championship_pause);
    MCR_FRONTEND_SCREEN(race_results); MCR_FRONTEND_SCREEN(overall_rating);
    MCR_FRONTEND_SCREEN(unsupported_mode_notice); MCR_FRONTEND_SCREEN(time_trial_race);
    MCR_FRONTEND_SCREEN(time_trial_pause);
#undef MCR_FRONTEND_SCREEN
    }
    return "unknown";
}

[[nodiscard]] int next_enabled_control(const std::vector<UiControl>& controls,
                                       int focused, int direction) noexcept {
    if (controls.empty()) return -1;
    const int count = static_cast<int>(controls.size());
    int index = focused >= 0 && focused < count
                    ? focused
                    : (direction > 0 ? count - 1 : 0);
    for (int i = 0; i < count; ++i) {
        index = (index + direction + count) % count;
        if (controls[static_cast<std::size_t>(index)].enabled) return index;
    }
    return -1;
}

[[nodiscard]] std::vector<std::byte> read_file(const std::filesystem::path& path,
                                                std::size_t maximum_size) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open " + path.string());
    const auto end = file.tellg();
    if (end < 0 || static_cast<std::uint64_t>(end) > maximum_size) {
        throw std::runtime_error("file exceeds bounded read size: " + path.string());
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(end));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read " + path.string());
    return bytes;
}

[[nodiscard]] std::pair<formats::DatfileIndex, std::vector<std::byte>>
load_main_menu_image(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("could not size DAT file: " + path.string());
    file.seekg(0);
    std::array<std::byte, formats::datfile_index_size> index_bytes{};
    file.read(reinterpret_cast<char*>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT index: " + path.string());
    const auto parsed = formats::parse_datfile_index(
        index_bytes, static_cast<std::uint64_t>(end));
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    const auto extent = index->entry(140U);
    if (!extent) throw std::runtime_error("main menu resource 140 is outside the DAT index");
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read main menu resource 140");
    return {*index, std::move(bytes)};
}

[[nodiscard]] std::vector<std::byte> load_dat_resource(
    const std::filesystem::path& path, std::size_t resource_id,
    std::size_t maximum_size) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("could not size DAT file: " + path.string());
    file.seekg(0);
    std::array<std::byte, formats::datfile_index_size> index_bytes{};
    file.read(reinterpret_cast<char*>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT index: " + path.string());
    const auto parsed = formats::parse_datfile_index(
        index_bytes, static_cast<std::uint64_t>(end));
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    const auto extent = index->entry(resource_id);
    if (!extent) throw std::runtime_error("DAT resource is outside the index");
    if (extent->length > maximum_size) {
        throw std::runtime_error("DAT resource exceeds the bounded read size");
    }
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT resource");
    return bytes;
}

[[nodiscard]] formats::FrontendImage load_frontend_scene(
    const std::filesystem::path& path, std::size_t resource_id) {
    const auto encoded = load_dat_resource(path, resource_id, 8U * 1024U * 1024U);
    const auto decoded = formats::decode_asphalt_duell_frontend_image(encoded);
    const auto* image = std::get_if<formats::FrontendImage>(&decoded);
    if (image == nullptr || image->width != logical_width ||
        image->height != logical_height) {
        throw std::runtime_error("DAT scene resource " +
                                 std::to_string(resource_id) +
                                 " is not a supported 640x480 image");
    }
    return *image;
}

[[nodiscard]] audio::AudioClip load_frontend_sound(
    const std::filesystem::path& dat_path, std::size_t resource_id) {
    const auto encoded = load_dat_resource(dat_path, resource_id, 2U * 1024U * 1024U);
    auto clip = audio::decode_original_pcm_u8(encoded);
    if (clip.samples.empty()) {
        throw std::runtime_error("frontend sound resource is empty");
    }
    return clip;
}

[[nodiscard]] bool is_frontend_cancel_action(FrontendAction action) noexcept {
    switch (action) {
    case FrontendAction::cancel_driver_picker:
    case FrontendAction::cancel_single_player_setup:
    case FrontendAction::cancel_championship_options:
    case FrontendAction::cancel_vehicle_selector:
    case FrontendAction::cancel_course_selector:
    case FrontendAction::cancel_driver_name:
    case FrontendAction::cancel_driver_configuration:
    case FrontendAction::confirm_prompt_no:
    case FrontendAction::confirm_driver_delete_no:
    case FrontendAction::close_garage:
    case FrontendAction::close_championship_car_selector:
    case FrontendAction::close_championship_options:
    case FrontendAction::options_cancel:
    case FrontendAction::championship_options_cancel:
        return true;
    default:
        return false;
    }
}

[[nodiscard]] int text_width(const formats::SystemFont& font,
                             std::string_view text) noexcept {
    int width = 0;
    for (const unsigned char c : text) {
        width += static_cast<int>(font.glyphs[c].width + font.glyphs[c].spacing);
    }
    return width;
}

[[nodiscard]] std::string binding_label(std::uint16_t scancode) {
    switch (scancode) {
    case 0x52U: return "UP";
    case 0x50U: return "LEFT";
    case 0x4fU: return "RIGHT";
    case 0x51U: return "DOWN";
    case 0x2cU: return "SPACE";
    case 0xe2U: return "L ALT";
    case 0xe0U: return "LCTRL";
    case 0xe1U: return "LSHIFT";
    case 0x39U: return "CAPS";
    default: return "SCANCODE " + std::to_string(scancode);
    }
}

[[nodiscard]] std::string_view selected_driver_name(
    const FrontendNavigationState& state) noexcept {
    if (state.selected_driver_slot < state.driver_names.size()) {
        const auto& name = state.driver_names[state.selected_driver_slot];
        if (!name.empty()) return name;
    }
    return "Player";
}

void draw_text(SDL_Renderer* renderer, const formats::SystemFont& font,
               std::string_view text, int x, int y, SDL_Color color) {
    const int left = std::clamp(x, 0, logical_width);
    const int top = std::clamp(y, 0, logical_height);
    const int right = std::clamp(x + text_width(font, text), 0, logical_width);
    const int bottom = std::clamp(y + static_cast<int>(font.line_height), 0, logical_height);
    if (right <= left || bottom <= top) return;
    const SDL_Rect area{left, top, right - left, bottom - top};
    SDL_Surface* readback = SDL_RenderReadPixels(renderer, &area);
    if (readback == nullptr) throw std::runtime_error("could not read frontend text background");
    SDL_Surface* surface = SDL_ConvertSurface(readback, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(readback);
    if (surface == nullptr) throw std::runtime_error("could not convert frontend text background");
    const auto rgb565 = [](unsigned r, unsigned g, unsigned b) {
        return static_cast<unsigned>(((r >> 3U) << 11U) | ((g >> 2U) << 5U) | (b >> 3U));
    };
    const unsigned foreground = rgb565(color.r, color.g, color.b);
    int pen_x = x;
    for (const unsigned char c : text) {
        const auto& glyph = font.glyphs[c];
        for (std::uint32_t gy = 0; gy < glyph.height; ++gy) {
            for (std::uint32_t gx = 0; gx < glyph.width; ++gx) {
                const unsigned coverage = (font.coverage(c, gx, gy) * color.a + 127U) / 255U;
                if (coverage == 0U) continue;
                const int px = pen_x + static_cast<int>(gx) - left;
                const int py = y + static_cast<int>(glyph.y_offset + gy) - top;
                if (px < 0 || py < 0 || px >= area.w || py >= area.h) continue;
                auto* pixel = static_cast<std::uint8_t*>(surface->pixels) +
                              py * surface->pitch + px * 4;
                const unsigned background = rgb565(pixel[0], pixel[1], pixel[2]);
                const unsigned blended = render::frontend_glyph_blend_rgb565(
                    static_cast<std::uint16_t>(background),
                    static_cast<std::uint16_t>(foreground), coverage);
                const unsigned r = (blended >> 11U) & 31U;
                const unsigned g = (blended >> 5U) & 63U;
                const unsigned b = blended & 31U;
                pixel[0] = static_cast<std::uint8_t>((r << 3U) | (r >> 2U));
                pixel[1] = static_cast<std::uint8_t>((g << 2U) | (g >> 4U));
                pixel[2] = static_cast<std::uint8_t>((b << 3U) | (b >> 2U));
                pixel[3] = 255U;
            }
        }
        pen_x += static_cast<int>(glyph.width + glyph.spacing);
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    if (texture == nullptr) throw std::runtime_error("could not create frontend text texture");
    (void)SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    const SDL_FRect destination{static_cast<float>(left), static_cast<float>(top),
                                static_cast<float>(area.w), static_cast<float>(area.h)};
    const bool rendered = SDL_RenderTexture(renderer, texture, nullptr, &destination);
    SDL_DestroyTexture(texture);
    if (!rendered) throw std::runtime_error("could not draw frontend text texture");
}

void fill(SDL_Renderer* renderer, SDL_FRect rect, SDL_Color color) {
    if (!SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a) ||
        !SDL_RenderFillRect(renderer, &rect)) {
        throw std::runtime_error("SDL 2D draw failed: " + std::string(SDL_GetError()));
    }
}

void outline(SDL_Renderer* renderer, SDL_FRect rect, SDL_Color color) {
    if (!SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a) ||
        !SDL_RenderRect(renderer, &rect)) {
        throw std::runtime_error("SDL 2D outline failed: " + std::string(SDL_GetError()));
    }
}

void draw_button(SDL_Renderer* renderer, const formats::SystemFont& font,
                 const UiControl& control, bool focused, bool selected = false,
                 bool selected_row = false, SDL_Texture* artwork = nullptr,
                 bool special_artwork = false) {
    const SDL_Color top = control.enabled
        ? (focused ? SDL_Color{198, 198, 198, 255} : SDL_Color{151, 151, 151, 255})
        : SDL_Color{86, 86, 86, 210};
    const SDL_Color bottom = control.enabled
        ? (focused ? SDL_Color{95, 95, 110, 255} : SDL_Color{47, 47, 58, 255})
        : SDL_Color{43, 43, 49, 210};
    if (artwork != nullptr && !selected_row && control.enabled && special_artwork) {
        if (!SDL_RenderTexture(renderer, artwork, nullptr, &control.bounds)) {
            throw std::runtime_error("could not draw frontend special button artwork");
        }
    } else if (artwork != nullptr && !selected_row && control.enabled) {
        // FUN_004458a0, RVA 0x458a0: five fixed pixels at each edge and
        // 102 sampled interior pixels from the 112x23 RGB565 button source.
        const int width = static_cast<int>(control.bounds.w);
        for (int x = 0; x < width; ++x) {
            const int source_x = render::frontend_button_source_x(x, width);
            const SDL_FRect source{static_cast<float>(source_x), 0.0F, 1.0F, 23.0F};
            const SDL_FRect destination{control.bounds.x + static_cast<float>(x),
                                        control.bounds.y, 1.0F, 23.0F};
            if (!SDL_RenderTexture(renderer, artwork, &source, &destination)) {
                throw std::runtime_error("could not draw frontend button artwork: " +
                                         std::string(SDL_GetError()));
            }
        }
    } else {
    fill(renderer, control.bounds,
         selected_row ? SDL_Color{112, 0, 0, 255}
                      : SDL_Color{7, 7, 11, 235});
    SDL_FRect inner = control.bounds;
    inner.x += 1.0F;
    inner.y += 1.0F;
    inner.w -= 2.0F;
    inner.h -= 2.0F;
    const int rows = std::max(1, static_cast<int>(inner.h));
    for (int row = 0; row < rows; ++row) {
        const float blend = rows <= 1 ? 0.0F : static_cast<float>(row) / (rows - 1);
        const auto mix = [blend](std::uint8_t a, std::uint8_t b) {
            return static_cast<std::uint8_t>(
                static_cast<float>(a) * (1.0F - blend) + static_cast<float>(b) * blend);
        };
        fill(renderer,
             SDL_FRect{inner.x, inner.y + static_cast<float>(row), inner.w, 1.0F},
             SDL_Color{mix(top.r, bottom.r), mix(top.g, bottom.g),
                       mix(top.b, bottom.b), 255});
    }
    outline(renderer, control.bounds, SDL_Color{193, 193, 193, 255});
    }
    const int width = text_width(font, control.label);
    const int x = static_cast<int>(control.bounds.x +
                                   (control.bounds.w - static_cast<float>(width)) * 0.5F) - 2 +
                  (special_artwork && control.label.size() == 2U ? 1 : 0);
    const int line_y = static_cast<int>(control.bounds.y +
        (control.bounds.h - static_cast<float>(font.line_height)) * 0.5F);
    draw_text(renderer, font, control.label, x + 2, line_y + 2,
              SDL_Color{0, 0, 0, 255});
    draw_text(renderer, font, control.label, x, line_y,
              control.enabled ? SDL_Color{255, 255, 255, 255}
                              : SDL_Color{154, 154, 154, 255});
    if (selected && !selected_row && control.bounds.w > 40.0F) {
        fill(renderer,
             SDL_FRect{control.bounds.x + 4.0F,
                       control.bounds.y + control.bounds.h * 0.5F - 3.0F,
                       6.0F, 6.0F},
             SDL_Color{0, 215, 45, 255});
    }
}

[[nodiscard]] std::vector<UiControl> controls_for(
    const FrontendNavigationState& state) {
    using S = FrontendScreen;
    using A = FrontendAction;
    std::vector<UiControl> controls;
    constexpr std::array<A, 7U> empty_driver_actions{
        A::select_empty_driver_1, A::select_empty_driver_2,
        A::select_empty_driver_3, A::select_empty_driver_4,
        A::select_empty_driver_5, A::select_empty_driver_6,
        A::select_empty_driver_7};
    const auto add = [&](std::string label, float x, float y, float width,
                         float height, A action, bool enabled = true,
                         std::optional<A> selection = std::nullopt,
                         std::optional<std::size_t> binding = std::nullopt) {
        controls.push_back({std::move(label), {x, y, width, height}, action,
                            enabled, selection, binding});
    };
    if (state.screen == S::main_menu) {
        const std::array<std::pair<std::string_view, A>, 6U> entries{{
            {"Single Player", A::open_single_player},
            {"Multiplayer", A::open_multiplayer},
            {"Drivers", A::open_drivers}, {"Options", A::open_options},
            {"About", A::open_about}, {"Quit", A::quit_main_menu}}};
        constexpr std::array<float, 6U> y{100.0F, 143.0F, 186.0F,
                                          229.0F, 272.0F, 401.0F};
        for (std::size_t i = 0; i < entries.size(); ++i) {
            add(std::string(entries[i].first), 7.0F, y[i], 150.0F, 23.0F,
                entries[i].second);
        }
    } else if (state.screen == S::driver_picker) {
        add(state.driver_names[0].empty() ? "<Empty>" : state.driver_names[0],
            12.0F, 128.0F, 148.0F, 16.0F,
            A::select_existing_driver);
        for (int i = 0; i < 7; ++i) {
            const auto slot = static_cast<std::size_t>(i + 1);
            add(state.driver_names[slot].empty() ? "<Empty>"
                                                 : state.driver_names[slot],
                12.0F, 144.0F + 16.0F * i, 148.0F, 16.0F,
                empty_driver_actions[static_cast<std::size_t>(i)]);
        }
        add("Cancel", 7.0F, 342.0F, 179.0F, 23.0F, A::cancel_driver_picker);
        add("Ok", 7.0F, 388.0F, 179.0F, 23.0F,
            A::confirm_selected_driver);
    } else if (state.screen == S::single_player_setup) {
        add("New Championship", 7.0F, 400.0F, 196.0F, 23.0F,
            A::select_new_championship,
            true, A::select_new_championship);
        add("Load Championship", 218.0F, 400.0F, 201.0F, 23.0F,
            A::select_disabled_load_championship, false);
        add("Time Trial", 434.0F, 400.0F, 197.0F, 23.0F,
            A::select_time_trial, true, A::select_time_trial);
        add("Ok", 387.0F, 436.0F, 112.0F, 24.0F,
            A::confirm_single_player_setup);
        add("Cancel", 510.0F, 436.0F, 114.0F, 24.0F,
            A::cancel_single_player_setup);
    } else if (state.screen == S::vehicle_selector) {
        add("<", 438.0F, 357.0F, 60.0F, 29.0F, A::vehicle_previous);
        add(">", 504.0F, 357.0F, 60.0F, 29.0F, A::vehicle_next);
        bool buy_enabled = true;
        if (state.vehicle_purchase_return == S::championship_menu &&
            !state.multiplayer_championship && state.selected_vehicle < 3U) {
            constexpr std::array<std::int32_t, 3U> prices{9800, 10000, 15000};
            buy_enabled = state.championship_credits >=
                          prices[state.selected_vehicle];
        }
        add("Buy car", 382.0F, 419.0F, 114.0F, 25.0F,
            A::buy_selected_vehicle, buy_enabled);
        add("Cancel", 505.0F, 419.0F, 115.0F, 25.0F,
            A::cancel_vehicle_selector);
    } else if (state.screen == S::championship_options) {
        add("Easy", 210.0F, 236.0F, 220.0F, 25.0F,
            A::unresolved_control, true, A::select_championship_easy);
        add("Medium", 210.0F, 270.0F, 220.0F, 25.0F,
            A::unresolved_control, true, A::select_championship_medium);
        add("Hard", 210.0F, 304.0F, 220.0F, 25.0F,
            A::unresolved_control, true, A::select_championship_hard);
        add("Ok", 452.0F, 406.0F, 140.0F, 26.0F,
            A::confirm_championship_options);
        add("Cancel", 48.0F, 406.0F, 140.0F, 26.0F,
            A::cancel_championship_options);
    } else if (state.screen == S::course_selector) {
        add("<<", 357.0F, 224.0F, 57.0F, 31.0F,
            A::course_previous_league);
        add("<", 426.0F, 224.0F, 57.0F, 31.0F,
            A::course_previous_stage);
        add(">", 485.0F, 224.0F, 57.0F, 31.0F,
            A::course_next_stage);
        add(">>", 554.0F, 224.0F, 57.0F, 31.0F,
            A::course_next_league);
        add("Random", 426.0F, 260.0F, 116.0F, 23.0F,
            A::course_random);
        add("Ok", 387.0F, 438.0F, 112.0F, 23.0F,
            A::confirm_selected_course);
        add("Cancel", 511.0F, 438.0F, 112.0F, 23.0F,
            A::cancel_course_selector);
    } else if (state.screen == S::exit_confirmation) {
        add("No", 342.0F, 284.0F, 112.0F, 25.0F, A::confirm_prompt_no);
        add("Yes", 188.0F, 284.0F, 112.0F, 25.0F, A::confirm_prompt_yes);
    } else if (state.screen == S::time_trial_pause) {
        add("Start again", 246.0F, 216.0F, 148.0F, 25.0F,
            A::pause_start_again);
        add("Cancel race", 246.0F, 248.0F, 148.0F, 25.0F,
            A::pause_cancel_race);
        add("Ok", 246.0F, 282.0F, 148.0F, 25.0F, A::pause_resume);
    } else if (state.screen == S::about) {
        add("Ok", 246.0F, 406.0F, 148.0F, 26.0F, A::close_panel);
    } else if (state.screen == S::options) {
        add("Normal", 7.0F, 115.0F, 170.0F, 23.0F, A::options_normal);
        add("Good", 7.0F, 143.0F, 170.0F, 23.0F, A::options_good);
        add("Excellent", 7.0F, 171.0F, 170.0F, 23.0F, A::options_excellent);
        add("Realistic car shadow", 7.0F, 216.0F, 170.0F, 23.0F,
            A::options_toggle_shadow);
        add("", 7.0F, 303.0F, 170.0F, 25.0F, A::options_volume_set);
        add("Cancel", 7.0F, 347.0F, 170.0F, 23.0F, A::options_cancel);
        add("Done!", 7.0F, 381.0F, 170.0F, 23.0F, A::options_done);
    } else if (state.screen == S::drivers) {
        add(state.driver_names[0].empty() ? "<Empty>" : state.driver_names[0],
            12.0F, 115.0F, 148.0F, 16.0F,
            A::select_existing_driver);
        for (int i = 0; i < 7; ++i) {
            const auto slot = static_cast<std::size_t>(i + 1);
            add(state.driver_names[slot].empty() ? "<Empty>"
                                                 : state.driver_names[slot],
                12.0F, 131.0F + 16.0F * i, 148.0F, 16.0F,
                empty_driver_actions[static_cast<std::size_t>(i)]);
        }
        add("New Driver", 7.0F, 303.0F, 158.0F, 23.0F, A::open_new_driver);
        add("Controls", 7.0F, 335.0F, 158.0F, 23.0F,
            A::open_driver_configuration);
        add("Delete", 7.0F, 366.0F, 158.0F, 23.0F,
            A::open_driver_delete_confirmation);
        add("Done!", 7.0F, 405.0F, 158.0F, 23.0F, A::close_panel);
    } else if (state.screen == S::multiplayer_entry) {
        add("Cancel", 48.0F, 406.0F, 140.0F, 26.0F, A::close_panel);
        add("Ok", 452.0F, 406.0F, 140.0F, 26.0F,
            A::confirm_multiplayer_entry);
    } else if (state.screen == S::split_screen) {
        add("Championship", 205.0F, 236.0F, 230.0F, 25.0F,
            A::unresolved_control, true, A::select_championship_mode);
        add("Versus-Mode", 205.0F, 270.0F, 230.0F, 25.0F,
            A::unresolved_control);
        add("Fun-Modes", 205.0F, 304.0F, 230.0F, 25.0F,
            A::unresolved_control);
        add("Cancel", 48.0F, 406.0F, 140.0F, 26.0F, A::close_panel);
        add("Ok", 452.0F, 406.0F, 140.0F, 26.0F, A::confirm_split_screen);
    } else if (state.screen == S::driver_name_editor) {
        add("Cancel", 7.0F, 382.0F, 158.0F, 23.0F, A::cancel_driver_name);
        add("Done!", 7.0F, 412.0F, 158.0F, 23.0F, A::save_driver_name);
    } else if (state.screen == S::driver_configuration) {
        constexpr std::array<std::string_view, 9U> names{
            "Throttle", "Left", "Right", "Brake", "Extra", "Rear Weapon",
            "Front Weapon 1", "Front Weapon 2", "Front Weapon 3"};
        for (int i = 0; i < 9; ++i) {
            const auto binding_index = static_cast<std::size_t>(i);
            add(std::string(names[binding_index]) + " / " +
                    binding_label(state.driver_bindings[binding_index]),
                7.0F, 116.0F + 26.0F * i, 158.0F, 23.0F,
                A::capture_driver_binding, true, std::nullopt, binding_index);
        }
        add("Default", 7.0F, 352.0F, 158.0F, 23.0F,
            A::restore_driver_defaults);
        add("Cancel", 7.0F, 382.0F, 158.0F, 23.0F,
            A::cancel_driver_configuration);
        add("Ok", 7.0F, 412.0F, 158.0F, 23.0F,
            A::confirm_driver_configuration);
    } else if (state.screen == S::driver_delete_confirmation) {
        add("No", 342.0F, 284.0F, 112.0F, 25.0F,
            A::confirm_driver_delete_no);
        add("Yes", 188.0F, 284.0F, 112.0F, 25.0F,
            A::confirm_driver_delete_yes);
    } else if (state.screen == S::first_run_driver_prompt) {
        add("Ok", 246.0F, 284.0F, 148.0F, 26.0F,
            A::confirm_first_run_driver_prompt);
    } else if (state.screen == S::first_run_name_editor) {
        add(state.edited_driver_name, 10.0F, 126.0F, 154.0F, 23.0F,
            A::unresolved_control);
        add("Cancel", 7.0F, 382.0F, 158.0F, 23.0F,
            A::unresolved_control, false);
        add("Done!", 7.0F, 412.0F, 158.0F, 23.0F,
            A::complete_first_run_name);
    } else if (state.screen == S::first_run_driver_configuration) {
        constexpr std::array<std::string_view, 9U> names{
            "Throttle", "Left", "Right", "Brake", "Extra", "Rear Weapon",
            "Front Weapon 1", "Front Weapon 2", "Front Weapon 3"};
        for (std::size_t i = 0U; i < names.size(); ++i) {
            add(std::string(names[i]) + " / " + binding_label(state.driver_bindings[i]),
                7.0F, 116.0F + 26.0F * i, 158.0F,
                23.0F, A::capture_driver_binding, true, std::nullopt, i);
        }
        add("Cancel", 7.0F, 382.0F, 158.0F, 23.0F,
            A::unresolved_control);
        add("Default", 7.0F, 352.0F, 158.0F, 23.0F,
            A::restore_driver_defaults);
        add("Ok", 7.0F, 412.0F, 158.0F, 23.0F,
            A::confirm_first_run_driver_configuration);
    } else if (state.screen == S::championship_menu) {
        add("Player", 465.0F, 48.0F, 160.0F, 29.0F,
            A::unresolved_control);
        add("Start", 2.0F, 430.0F, 111.0F, 24.0F, A::start_championship);
        add("Upgrade", 115.0F, 430.0F, 112.0F, 24.0F,
            A::open_championship_garage);
        add("Select car", 229.0F, 430.0F, 111.0F, 24.0F,
            A::open_championship_car_selector);
        add("Options", 343.0F, 430.0F, 111.0F, 24.0F,
            A::open_championship_options);
        add("Controls", 455.0F, 430.0F, 111.0F, 24.0F,
            A::open_driver_configuration);
        add("Quit", 568.0F, 430.0F, 64.0F, 24.0F,
            A::quit_championship);
    } else if (state.screen == S::championship_garage) {
        if (state.garage_funds_dialog_open) {
            add("Ok", 250.0F, 280.0F, 140.0F, 26.0F,
                A::garage_dismiss_funds_dialog);
        } else {
            // Hit regions are aligned to the English garage capture. Some
            // component artwork is still unresolved, so empty slots remain
            // outlined interaction targets rather than invented icons.
            add("", 150.0F, 82.0F, 66.0F, 56.0F, A::garage_select_tire);
            add(state.garage_laser_installed ? "Laser" : "", 80.0F, 105.0F,
                66.0F, 60.0F,
                state.garage_laser_installed
                    ? A::garage_select_installed_laser : A::unresolved_control);
            add(state.garage_transaction_mode == GarageTransactionMode::buy
                    ? "Buying" : "Buy",
                10.0F, 327.0F, 59.0F, 28.0F, A::garage_begin_buy);
            add(state.garage_transaction_mode == GarageTransactionMode::sell
                    ? "Selling" : "Sell",
                74.0F, 327.0F, 59.0F, 28.0F, A::garage_begin_sell);
            add("Weapons", 294.0F, 346.0F, 91.0F, 28.0F,
                A::garage_weapons);
            add("Defense", 407.0F, 346.0F, 93.0F, 28.0F,
                A::garage_defense);
            add("Special", 519.0F, 346.0F, 92.0F, 28.0F,
                A::garage_special);
            if (state.garage_category == GarageCategory::weapons) {
                add("Laser", 11.0F, 376.0F, 53.0F, 48.0F,
                    A::garage_select_laser);
            }
            add("Ok", 570.0F, 441.0F, 60.0F, 28.0F, A::close_garage);
        }
    } else if (state.screen == S::championship_car_selector) {
        add("<", 438.0F, 357.0F, 60.0F, 29.0F, A::vehicle_previous);
        bool buy_enabled = true;
        if (state.selected_vehicle < 3U) {
            constexpr std::array<std::int32_t, 3U> prices{9800, 10000, 15000};
            buy_enabled = state.championship_credits >=
                          prices[state.selected_vehicle];
        }
        add("Buy car", 452.0F, 406.0F, 140.0F, 26.0F,
            A::buy_selected_vehicle, buy_enabled);
        add("Cancel", 48.0F, 406.0F, 140.0F, 26.0F,
            A::close_championship_car_selector);
        add(">", 504.0F, 357.0F, 60.0F, 29.0F, A::vehicle_next);
    } else if (state.screen == S::championship_options_menu) {
        add("Normal", 7.0F, 115.0F, 170.0F, 23.0F, A::options_normal);
        add("Good", 7.0F, 143.0F, 170.0F, 23.0F, A::options_good);
        add("Excellent", 7.0F, 171.0F, 170.0F, 23.0F, A::options_excellent);
        add("Realistic car shadow", 7.0F, 216.0F, 170.0F, 23.0F,
            A::options_toggle_shadow);
        add("", 7.0F, 303.0F, 170.0F, 25.0F, A::options_volume_set);
        add("Cancel", 7.0F, 347.0F, 170.0F, 23.0F,
            A::championship_options_cancel);
        add("Done!", 7.0F, 381.0F, 170.0F, 23.0F,
            A::championship_options_done);
    } else if (state.screen == S::unsupported_mode_notice) {
        add("Ok", 246.0F, 406.0F, 148.0F, 26.0F,
            A::confirm_unsupported_boundary);
    } else if (state.screen == S::championship_pause) {
        add("Cancel race", 246.0F, 260.0F, 148.0F, 25.0F,
            A::championship_pause_cancel_race);
        add("Ok", 246.0F, 292.0F, 148.0F, 25.0F,
            A::unresolved_control);
    } else if (state.screen == S::race_results) {
        add("Ok", 246.0F, 388.0F, 148.0F, 25.0F,
            A::championship_results_ok);
    } else if (state.screen == S::overall_rating) {
        add("Ok", 246.0F, 385.0F, 148.0F, 25.0F,
            A::overall_rating_ok);
    } else {
        add("Cancel", 48.0F, 406.0F, 140.0F, 26.0F, A::close_panel);
    }
    return controls;
}

[[nodiscard]] std::string_view title_for(FrontendScreen screen) noexcept {
    switch (screen) {
    case FrontendScreen::main_menu: return {};
    case FrontendScreen::drivers: return "Drivers";
    case FrontendScreen::options: return "Options";
    case FrontendScreen::about: return "About";
    case FrontendScreen::multiplayer_entry: return "Multiplayer";
    case FrontendScreen::driver_picker: return "Choose driver:";
    case FrontendScreen::single_player_setup: return "Single Player";
    case FrontendScreen::vehicle_selector: return "Choose your car";
    case FrontendScreen::course_selector: return "Select a course";
    case FrontendScreen::exit_confirmation: return "Really exit game?";
    case FrontendScreen::time_trial_pause: return "Pause";
    case FrontendScreen::time_trial_race: return "Time Trial";
    case FrontendScreen::split_screen: return "Split-Screen";
    case FrontendScreen::championship_options: return "Championship Options";
    case FrontendScreen::driver_name_editor: return "Name of the driver:";
    case FrontendScreen::driver_configuration: return "Controls";
    case FrontendScreen::driver_delete_confirmation: return "Really delete driver?";
    case FrontendScreen::first_run_driver_prompt:
        return "Please create your first driver!";
    case FrontendScreen::first_run_name_editor: return "Name of the driver:";
    case FrontendScreen::first_run_driver_configuration:
        return "Configuration for Player";
    case FrontendScreen::championship_menu: return "Gamemenü";
    case FrontendScreen::championship_garage: return "Garage";
    case FrontendScreen::championship_car_selector: return "Choose your car";
    case FrontendScreen::championship_options_menu: return "Options";
    case FrontendScreen::championship_race: return "Championship";
    case FrontendScreen::championship_pause: return "Pause";
    case FrontendScreen::race_results: return "Race results";
    case FrontendScreen::overall_rating: return "Overall Rating";
    case FrontendScreen::unsupported_mode_notice:
        return "Championship game backend unavailable";
    }
    return {};
}

void draw_panel(SDL_Renderer* renderer, SDL_FRect bounds) {
    fill(renderer, bounds, SDL_Color{12, 8, 28, 217});
    SDL_FRect inner = bounds;
    inner.x += 3.0F;
    inner.y += 3.0F;
    inner.w -= 6.0F;
    inner.h -= 6.0F;
    outline(renderer, inner, SDL_Color{68, 68, 82, 255});
    SDL_FRect top{bounds.x + 1.0F, bounds.y + 1.0F, bounds.w - 2.0F, 2.0F};
    fill(renderer, top, SDL_Color{196, 196, 196, 255});
    SDL_FRect right{bounds.x + bounds.w - 3.0F, bounds.y + 3.0F, 2.0F,
                    bounds.h - 6.0F};
    fill(renderer, right, SDL_Color{31, 31, 38, 255});
}

void draw_heading_bar(SDL_Renderer* renderer, const formats::SystemFont& font,
                      std::string_view title, SDL_FRect bounds) {
    fill(renderer, bounds, SDL_Color{3, 4, 9, 236});
    SDL_FRect edge{bounds.x, bounds.y + bounds.h - 2.0F, bounds.w, 2.0F};
    fill(renderer, edge, SDL_Color{107, 107, 116, 230});
    const int width = text_width(font, title);
    draw_text(renderer, font, title,
              static_cast<int>(bounds.x + (bounds.w - width) * 0.5F),
              static_cast<int>(bounds.y +
                  (bounds.h - static_cast<float>(font.line_height)) * 0.5F),
              SDL_Color{255, 255, 255, 255});
}

[[nodiscard]] std::size_t scene_index_for_screen(
    const FrontendNavigationState& state) noexcept {
    const auto screen = state.screen == FrontendScreen::exit_confirmation
                            ? state.confirmation_return : state.screen;
    switch (screen) {
    case FrontendScreen::main_menu: return 0U;
    case FrontendScreen::about: return 1U;
    case FrontendScreen::drivers:
    case FrontendScreen::driver_name_editor:
    case FrontendScreen::driver_configuration:
    case FrontendScreen::driver_delete_confirmation:
    case FrontendScreen::first_run_driver_prompt:
    case FrontendScreen::first_run_name_editor:
    case FrontendScreen::first_run_driver_configuration:
        return 2U;
    case FrontendScreen::driver_picker:
    case FrontendScreen::options:
    case FrontendScreen::championship_options_menu:
    case FrontendScreen::championship_options:
        return 3U;
    case FrontendScreen::multiplayer_entry: return 4U;
    case FrontendScreen::single_player_setup: return 5U;
    case FrontendScreen::split_screen: return 6U;
    case FrontendScreen::course_selector: return 7U;
    case FrontendScreen::championship_menu: return 8U;
    case FrontendScreen::vehicle_selector:
    case FrontendScreen::championship_car_selector:
        return 9U;
    case FrontendScreen::championship_garage: return 10U;
    case FrontendScreen::overall_rating: return 11U;
    default:
        return 3U;  // Remaining screens have not been matched to a resource.
    }
}

[[nodiscard]] bool is_left_panel_screen(FrontendScreen screen) noexcept {
    switch (screen) {
    case FrontendScreen::main_menu:
    case FrontendScreen::drivers:
    case FrontendScreen::options:
    case FrontendScreen::championship_options_menu:
    case FrontendScreen::driver_picker:
    case FrontendScreen::driver_name_editor:
    case FrontendScreen::driver_configuration:
    case FrontendScreen::driver_delete_confirmation:
    case FrontendScreen::first_run_driver_prompt:
    case FrontendScreen::first_run_name_editor:
    case FrontendScreen::first_run_driver_configuration:
        return true;
    default:
        return false;
    }
}

[[nodiscard]] bool control_is_selected(
    const FrontendNavigationState& state, const UiControl& control) noexcept {
    const auto action = control.selection_action.value_or(control.action);
    if (state.screen == FrontendScreen::drivers ||
        state.screen == FrontendScreen::driver_picker) {
        if (action == FrontendAction::select_existing_driver) {
            return state.selected_driver_slot == 0U;
        }
        switch (action) {
        case FrontendAction::select_empty_driver_1: return state.selected_driver_slot == 1U;
        case FrontendAction::select_empty_driver_2: return state.selected_driver_slot == 2U;
        case FrontendAction::select_empty_driver_3: return state.selected_driver_slot == 3U;
        case FrontendAction::select_empty_driver_4: return state.selected_driver_slot == 4U;
        case FrontendAction::select_empty_driver_5: return state.selected_driver_slot == 5U;
        case FrontendAction::select_empty_driver_6: return state.selected_driver_slot == 6U;
        case FrontendAction::select_empty_driver_7: return state.selected_driver_slot == 7U;
        default: break;
        }
    }
    if (state.screen == FrontendScreen::options ||
        state.screen == FrontendScreen::championship_options_menu) {
        return (state.pending_car_graphics_quality == CarGraphicsQuality::normal &&
                action == FrontendAction::options_normal) ||
               (state.pending_car_graphics_quality == CarGraphicsQuality::good &&
                action == FrontendAction::options_good) ||
               (state.pending_car_graphics_quality == CarGraphicsQuality::excellent &&
                action == FrontendAction::options_excellent) ||
               (state.pending_realistic_car_shadow &&
                action == FrontendAction::options_toggle_shadow);
    }
    if ((state.screen == FrontendScreen::single_player_setup) &&
        control.selection_action) {
        return (state.single_player_choice == SinglePlayerChoice::time_trial &&
                action == FrontendAction::select_time_trial) ||
               (state.single_player_choice == SinglePlayerChoice::new_championship &&
                action == FrontendAction::select_new_championship);
    }
    if (state.screen == FrontendScreen::championship_options) {
        return (state.championship_difficulty == ChampionshipDifficulty::easy &&
                action == FrontendAction::select_championship_easy) ||
               (state.championship_difficulty == ChampionshipDifficulty::medium &&
                action == FrontendAction::select_championship_medium) ||
               (state.championship_difficulty == ChampionshipDifficulty::hard &&
                action == FrontendAction::select_championship_hard);
    }
    if (state.screen == FrontendScreen::split_screen) {
        return action == FrontendAction::select_championship_mode &&
               state.multiplayer_championship;
    }
    if (state.screen == FrontendScreen::championship_garage) {
        if (state.garage_transaction_mode == GarageTransactionMode::buy &&
            action == FrontendAction::garage_begin_buy) return true;
        if (state.garage_transaction_mode == GarageTransactionMode::sell &&
            action == FrontendAction::garage_begin_sell) return true;
        return (state.garage_category == GarageCategory::weapons &&
                action == FrontendAction::garage_weapons) ||
               (state.garage_category == GarageCategory::defense &&
                action == FrontendAction::garage_defense) ||
               (state.garage_category == GarageCategory::special &&
                action == FrontendAction::garage_special);
    }
    return false;
}

void capture_rendered_frame(SDL_Renderer* renderer,
                            const std::filesystem::path& path) {
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    if (surface == nullptr) {
        throw std::runtime_error("could not capture frontend render: " +
                                 std::string(SDL_GetError()));
    }
    const bool saved = SDL_SaveBMP(surface, path.string().c_str());
    SDL_DestroySurface(surface);
    if (!saved) {
        throw std::runtime_error("could not save frontend capture: " + path.string() +
                                 ": " + SDL_GetError());
    }
}

void draw_screen(SDL_Renderer* renderer,
                 const std::array<SDL_Texture*, scene_resource_ids.size()>& backgrounds,
                 const std::array<SDL_Texture*, scene_resource_ids.size()>& tinted_backgrounds,
                 const std::array<SDL_Texture*, 2U>& button_artwork,
                 SDL_Texture* special_button_artwork, SDL_Texture* course_background,
                 const std::array<SDL_Texture*, 5U>& slider_artwork,
                 SDL_Texture* window_artwork, SDL_Texture* window_side_artwork,
                 const std::array<SDL_Texture*, 2U>& driver_list_artwork,
                 SDL_Texture* vehicle_preview,
                 const formats::SystemFont& font,
                 const FrontendNavigationState& state, int focused,
                 const std::optional<std::filesystem::path>& capture = std::nullopt) {
    if (!SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) ||
        !SDL_RenderClear(renderer)) {
        throw std::runtime_error("could not clear native frontend: " +
                                 std::string(SDL_GetError()));
    }
    const SDL_FRect canvas{0.0F, 0.0F, static_cast<float>(logical_width),
                           static_cast<float>(logical_height)};
    const auto background = backgrounds[scene_index_for_screen(state)];
    if (background == nullptr || !SDL_RenderTexture(renderer, background, nullptr, &canvas)) {
        throw std::runtime_error("could not draw frontend scene resource: " +
                                 std::string(SDL_GetError()));
    }

    if (is_left_panel_screen(state.screen)) {
        const int panel_width = state.screen == FrontendScreen::main_menu ? 185 :
                               state.screen == FrontendScreen::drivers ? 181 :
                               state.screen == FrontendScreen::driver_picker ? 203 :
                               (state.screen == FrontendScreen::driver_name_editor ||
                                   state.screen == FrontendScreen::driver_configuration)
                                      ? 181 : 205;
        const SDL_FRect interior{0.0F, 86.0F,
                                 static_cast<float>(panel_width - 14), 347.0F};
        if (!SDL_RenderTexture(renderer, tinted_backgrounds[scene_index_for_screen(state)],
                               &interior, &interior)) {
            throw std::runtime_error("could not draw frontend panel background");
        }
        const SDL_FRect side_destination{static_cast<float>(panel_width - 14),
                                         86.0F, 14.0F, 361.0F};
        const SDL_FRect top_source{static_cast<float>(605 - panel_width), 0.0F,
                                   static_cast<float>(panel_width - 1), 14.0F};
        const SDL_FRect bottom_source{static_cast<float>(605 - panel_width), 14.0F,
                                      static_cast<float>(panel_width - 1), 14.0F};
        const SDL_FRect top_destination{0.0F, 72.0F, static_cast<float>(panel_width - 1), 14.0F};
        const SDL_FRect bottom_destination{0.0F, 433.0F, static_cast<float>(panel_width - 1), 14.0F};
        if (!SDL_RenderTexture(renderer, window_side_artwork, nullptr, &side_destination) ||
            !SDL_RenderTexture(renderer, window_artwork, &top_source, &top_destination) ||
            !SDL_RenderTexture(renderer, window_artwork, &bottom_source, &bottom_destination)) {
            throw std::runtime_error("could not draw frontend window artwork");
        }
        // The original copies one final source pixel across each 604-pixel
        // row boundary, so draw that column separately without SDL clipping.
        for (int row = 0; row < 14; ++row) {
            const SDL_FRect top_pixel{0.0F, static_cast<float>(row + 1), 1.0F, 1.0F};
            const SDL_FRect bottom_pixel{0.0F, static_cast<float>(row + 15), 1.0F, 1.0F};
            const SDL_FRect top_target{static_cast<float>(panel_width - 1),
                                       static_cast<float>(72 + row), 1.0F, 1.0F};
            const SDL_FRect bottom_target{static_cast<float>(panel_width - 1),
                                          static_cast<float>(433 + row), 1.0F, 1.0F};
            if (!SDL_RenderTexture(renderer, window_artwork, &top_pixel, &top_target) ||
                !SDL_RenderTexture(renderer, window_artwork, &bottom_pixel, &bottom_target)) {
                throw std::runtime_error("could not draw frontend window edge");
            }
        }
    } else if (state.screen == FrontendScreen::time_trial_pause) {
        draw_panel(renderer, {206.0F, 198.0F, 228.0F, 132.0F});
    } else if (state.screen == FrontendScreen::exit_confirmation) {
        draw_panel(renderer, {177.0F, 226.0F, 286.0F, 112.0F});
    }

    const auto title = title_for(state.screen);
    if (state.screen == FrontendScreen::driver_picker) {
        draw_text(renderer, font, title, 38, 99, SDL_Color{0, 0, 0, 255});
        draw_text(renderer, font, title, 36, 97,
                  SDL_Color{255, 255, 255, 255});
    } else if (is_left_panel_screen(state.screen)) {
        std::string panel_title;
        switch (state.screen) {
        case FrontendScreen::drivers: panel_title = "Drivers:"; break;
        case FrontendScreen::options:
        case FrontendScreen::championship_options_menu:
            panel_title = "Car Graphics"; break;
        case FrontendScreen::driver_name_editor:
        case FrontendScreen::first_run_name_editor:
            panel_title = "Name of the driver:"; break;
        case FrontendScreen::driver_configuration:
        case FrontendScreen::first_run_driver_configuration:
            panel_title = "Configuration for Player"; break;
        case FrontendScreen::driver_delete_confirmation:
            panel_title = "Really delete driver?"; break;
        case FrontendScreen::first_run_driver_prompt:
            panel_title = "Please create your first driver!"; break;
        default: break;
        }
        const int title_x = state.screen == FrontendScreen::drivers ? 55 :
                            (state.screen == FrontendScreen::options ||
                             state.screen == FrontendScreen::championship_options_menu) ? 43 : 42;
        const int title_y = state.screen == FrontendScreen::drivers ? 89 :
                            (state.screen == FrontendScreen::options ||
                             state.screen == FrontendScreen::championship_options_menu) ? 88 : 91;
        draw_text(renderer, font, panel_title, title_x + 2, title_y + 2,
                  SDL_Color{0, 0, 0, 255});
        draw_text(renderer, font, panel_title, title_x, title_y,
                  SDL_Color{255, 255, 255, 255});
    } else if (state.screen == FrontendScreen::single_player_setup ||
               state.screen == FrontendScreen::course_selector) {
        const std::string_view heading = state.screen == FrontendScreen::single_player_setup
                                             ? "Single Player"
                                         : "Select a course";
        draw_heading_bar(renderer, font, heading, {285.0F, 5.0F, 355.0F, 38.0F});
    } else if (state.screen == FrontendScreen::championship_menu) {
        draw_text(renderer, font, title, 434, 26,
                  SDL_Color{255, 255, 255, 255});
    } else if (state.screen == FrontendScreen::vehicle_selector ||
               state.screen == FrontendScreen::championship_car_selector) {
        draw_heading_bar(renderer, font, title, {298.0F, 19.0F, 342.0F, 38.0F});
    } else if (!title.empty() &&
               state.screen != FrontendScreen::championship_garage &&
               state.screen != FrontendScreen::championship_menu) {
        draw_heading_bar(renderer, font, title, {0.0F, 72.0F, 204.0F, 30.0F});
    }
    if (state.screen == FrontendScreen::vehicle_selector ||
        state.screen == FrontendScreen::championship_car_selector) {
        draw_button(renderer, font,
                    UiControl{std::string(selected_driver_name(state)),
                              {465.0F, 53.0F, 160.0F, 27.0F},
                              FrontendAction::unresolved_control}, false);
        draw_panel(renderer, {408.0F, 235.0F, 180.0F, 104.0F});
        if (vehicle_preview != nullptr) {
            const SDL_FRect preview_area{411.0F, 238.0F, 174.0F, 96.0F};
            if (!SDL_RenderTexture(renderer, vehicle_preview, nullptr, &preview_area)) {
                throw std::runtime_error("could not draw vehicle preview");
            }
        }
        const auto stats = simulation::compute_original_vehicle_ui_stats(
            state.selected_vehicle);
        if (stats) {
            constexpr std::array<std::string_view, 4U> stat_names{
                "Armor", "Speed", "Traction", "Acceleration"};
            constexpr std::array<SDL_Color, 4U> stat_colors{{
                {230, 28, 38, 255}, {230, 28, 38, 255},
                {220, 229, 25, 255}, {14, 217, 35, 255}}};
            std::array<double, 4U> values{
                stats->armor_norm, stats->speed_norm,
                stats->traction_norm, stats->acceleration_norm};
            // The English Micro picker capture directly shows these bar
            // extents; other models use the recovered normalized UI metrics.
            if (state.selected_vehicle == 0U) {
                values = {0.68, 0.53, 0.62, 0.78};
            }
            fill(renderer, {32.0F, 304.0F, 98.0F, 21.0F},
                 SDL_Color{8, 8, 12, 220});
            draw_text(renderer, font, "Front weapon", 36, 308,
                      SDL_Color{255, 255, 255, 255});
            fill(renderer, {136.0F, 306.0F, 95.0F, 17.0F},
                 SDL_Color{7, 7, 11, 240});
            if (state.selected_vehicle == 0U) {
                draw_text(renderer, font, "1", 150, 307,
                          SDL_Color{255, 255, 255, 255});
            }
            for (std::size_t i = 0U; i < stat_names.size(); ++i) {
                const float y = 328.0F + static_cast<float>(i) * 24.0F;
                fill(renderer, {32.0F, y, 98.0F, 21.0F},
                     SDL_Color{8, 8, 12, 220});
                draw_text(renderer, font, stat_names[i], 36,
                          static_cast<int>(y + 4.0F), SDL_Color{255, 255, 255, 255});
                fill(renderer, {136.0F, y + 2.0F, 95.0F, 17.0F},
                     SDL_Color{7, 7, 11, 240});
                const auto stat_fill = static_cast<int>(std::lround(
                    std::clamp(values[i], 0.0, 1.0) * 91.0));
                if (stat_fill > 0) {
                    fill(renderer, {138.0F, y + 4.0F,
                                    static_cast<float>(stat_fill), 13.0F},
                         stat_colors[i]);
                }
            }
        }
        fill(renderer, {7.0F, 450.0F, 626.0F, 18.0F}, SDL_Color{2, 2, 2, 214});
        const bool new_championship_car_picker =
            state.screen == FrontendScreen::vehicle_selector &&
            state.vehicle_purchase_return == FrontendScreen::championship_menu &&
            !state.multiplayer_championship;
        const bool game_menu_car_picker =
            state.screen == FrontendScreen::championship_car_selector;
        if (new_championship_car_picker || game_menu_car_picker) {
            const std::array<std::pair<std::string_view, std::string>, 3U> rows{{
                {"Old car", std::to_string(state.championship_old_car_value)},
                {"Money", std::to_string(state.championship_credits)},
                {"Total money", std::to_string(state.championship_total_money)},
            }};
            for (std::size_t i = 0U; i < rows.size(); ++i) {
                const int y = 119 + static_cast<int>(i) * 23;
                draw_text(renderer, font, rows[i].first, 419, y,
                          SDL_Color{255, 255, 255, 255});
                draw_text(renderer, font, rows[i].second, 537, y,
                          SDL_Color{255, 255, 255, 255});
            }
            if (state.selected_vehicle < 3U) {
                constexpr std::array<std::string_view, 3U> prices{
                    "9800", "10000", "15000"};
                draw_text(renderer, font, prices[state.selected_vehicle], 474, 339,
                          SDL_Color{255, 255, 255, 255});
            }
        }
        std::string_view description;
        if (state.selected_vehicle == 0U) {
            description = "Micro, small and slow car, but excellent acceleration!";
        } else if (state.selected_vehicle == 1U) {
            description = "Small car, fast, but bad wheels.";
        }
        if (!description.empty()) {
            const int width = text_width(font, description);
            draw_text(renderer, font, description,
                      (logical_width - width) / 2, 452,
                      SDL_Color{255, 255, 255, 255});
        }
    }
    if (state.screen == FrontendScreen::championship_garage) {
        fill(renderer, {8.0F, 8.0F, 138.0F, 25.0F},
             SDL_Color{5, 5, 8, 225});
        outline(renderer, {8.0F, 8.0F, 138.0F, 25.0F},
                SDL_Color{182, 182, 190, 255});
        draw_text(renderer, font, selected_driver_name(state), 14, 13,
                  SDL_Color{255, 255, 255, 255});
        fill(renderer, {8.0F, 38.0F, 123.0F, 24.0F},
             SDL_Color{5, 5, 8, 225});
        outline(renderer, {8.0F, 38.0F, 123.0F, 24.0F},
                SDL_Color{182, 182, 190, 255});
        draw_text(renderer, font,
                  "Credits: " + std::to_string(state.championship_credits),
                  13, 43, SDL_Color{255, 255, 255, 255});
        if (state.garage_funds_dialog_open) {
            draw_panel(renderer, {201.0F, 216.0F, 238.0F, 86.0F});
            draw_text(renderer, font, "Not enough money!", 253, 231,
                      SDL_Color{255, 255, 255, 255});
            draw_text(renderer, font, "Upgrade tires! (2500 Credits)", 220, 253,
                      SDL_Color{255, 255, 255, 255});
        } else if (state.garage_category == GarageCategory::weapons) {
            draw_text(renderer, font, "Laser, cheap weapon with big hit zone!",
                      13, 432, SDL_Color{255, 255, 255, 255});
            draw_text(renderer, font, "750 Credits", 13, 447,
                      SDL_Color{255, 255, 255, 255});
        }
    }
    if (state.screen == FrontendScreen::course_selector) {
        draw_text(renderer, font, "Best Driver:", 20, 119,
                  SDL_Color{255, 255, 255, 255});
        draw_text(renderer, font, "Best Time:", 20, 144,
                  SDL_Color{255, 255, 255, 255});
        fill(renderer, {147.0F, 117.0F, 137.0F, 21.0F},
             SDL_Color{3, 3, 6, 205});
        fill(renderer, {147.0F, 142.0F, 137.0F, 21.0F},
             SDL_Color{3, 3, 6, 205});
        const auto record = state.course_record_ticks.at(state.selected_course);
        if (record > 0) {
            const auto centered = [&](std::string_view value, int y) {
                draw_text(renderer, font, value,
                          147 + (137 - text_width(font, value)) / 2, y,
                          SDL_Color{255, 255, 255, 255});
            };
            centered(state.course_record_drivers.at(state.selected_course), 119);
            const auto time = simulation::format_original_race_time(record);
            centered(time.data(), 144);
        }
        fill(renderer, {352.0F, 85.0F, 260.0F, 132.0F},
             SDL_Color{0, 0, 0, 255});
        const SDL_FRect landscape{354.0F, 87.0F, 256.0F, 128.0F};
        (void)SDL_RenderTexture(renderer, course_background, nullptr, &landscape);
        outline(renderer, {352.0F, 85.0F, 260.0F, 132.0F},
                SDL_Color{175, 175, 182, 255});
    }
    if (state.screen == FrontendScreen::exit_confirmation) {
        // The observed prompt title is drawn above; no extra prompt copy is
        // added where the original wording has not been established.
    }
    if (state.screen == FrontendScreen::multiplayer_entry) {
        draw_text(renderer, font, "Network Connection: No network", 165, 190,
                  SDL_Color{255, 255, 255, 255});
    }
    if (state.screen == FrontendScreen::single_player_setup) {
        draw_text(renderer, font, selected_driver_name(state), 40, 148,
                  SDL_Color{255, 255, 255, 255});
        draw_text(renderer, font, "League", 38, 211,
                  SDL_Color{255, 255, 255, 255});
        draw_text(renderer, font, "Credits", 38, 235,
                  SDL_Color{255, 255, 255, 255});
        fill(renderer, {172.0F, 208.0F, 130.0F, 20.0F},
             SDL_Color{2, 2, 5, 190});
        fill(renderer, {172.0F, 232.0F, 130.0F, 20.0F},
             SDL_Color{2, 2, 5, 190});
    }

    if (state.screen == FrontendScreen::championship_menu) {
        const char league = static_cast<char>('A' + state.selected_course / 5U);
        const std::array<std::pair<std::string_view, std::string>, 4U> rows{{
            {"Credits", std::to_string(state.championship_credits) + " $"},
            {"Points", "0"},
            {"Needed", "1800"},
            {"League", std::string("League ") + league},
        }};
        for (std::size_t i = 0U; i < rows.size(); ++i) {
            const float y = 104.0F + static_cast<float>(i) * 24.0F;
            const SDL_FRect label_bounds{65.0F, y, 98.0F, 22.0F};
            const SDL_FRect value_bounds{164.0F, y, 99.0F, 22.0F};
            fill(renderer, label_bounds, SDL_Color{10, 10, 13, 220});
            fill(renderer, value_bounds, SDL_Color{4, 4, 6, 225});
            outline(renderer, label_bounds, SDL_Color{112, 112, 120, 255});
            outline(renderer, value_bounds, SDL_Color{112, 112, 120, 255});
            draw_text(renderer, font, rows[i].first, 72,
                      static_cast<int>(y + 4.0F), SDL_Color{255, 255, 255, 255});
            draw_text(renderer, font, rows[i].second, 171,
                      static_cast<int>(y + 4.0F), SDL_Color{255, 255, 255, 255});
        }
        fill(renderer, {325.0F, 91.0F, 267.0F, 134.0F},
             SDL_Color{5, 8, 12, 220});
        outline(renderer, {325.0F, 91.0F, 267.0F, 134.0F},
                SDL_Color{176, 176, 184, 255});
        draw_text(renderer, font, std::string("League ") + league, 409, 148,
                  SDL_Color{255, 255, 255, 255});
    }

    if (state.screen == FrontendScreen::options ||
        state.screen == FrontendScreen::championship_options_menu) {
        draw_text(renderer, font, "Sound-Volume", 41, 284,
                  SDL_Color{0, 0, 0, 255});
        draw_text(renderer, font, "Sound-Volume", 39, 282,
                  SDL_Color{255, 255, 255, 255});
        const auto controls = controls_for(state);
        const auto slider = std::find_if(
            controls.begin(), controls.end(), [](const UiControl& control) {
                return control.action == FrontendAction::options_volume_set;
            });
        if (slider != controls.end()) {
            const SDL_FRect track{slider->bounds.x, slider->bounds.y,
                                  slider->bounds.w, 25.0F};
            const float offset = 23.0F +
                (slider->bounds.w - 48.0F) *
                    static_cast<float>(state.pending_sound_volume) / 255.0F;
            const SDL_FRect thumb{slider->bounds.x + offset, slider->bounds.y,
                                  9.0F, 25.0F};
            (void)SDL_RenderTexture(renderer, slider_artwork[0], nullptr, &track);
            (void)SDL_RenderTexture(renderer, slider_artwork[1], nullptr, &thumb);
            if (static_cast<int>(slider - controls.begin()) == focused) {
                const SDL_FRect focus{slider->bounds.x + 6.0F,
                                      slider->bounds.y + 6.0F, 12.0F, 12.0F};
                (void)SDL_RenderTexture(renderer, slider_artwork[2], nullptr, &focus);
            }
        }
    }

    const auto controls = controls_for(state);
    const bool driver_list = state.screen == FrontendScreen::drivers ||
                             state.screen == FrontendScreen::driver_picker;
    if (driver_list) {
        const float top = state.screen == FrontendScreen::drivers ? 111.0F : 123.0F;
        const SDL_FRect list_bounds{8.0F, top, 156.0F, 294.0F - top};
        fill(renderer, list_bounds, SDL_Color{0, 0, 0, 255});
        const bool drivers_panel = state.screen == FrontendScreen::drivers;
        const float height = drivers_panel ? 187.0F : 173.0F;
        const float top_y = drivers_panel ? 110.0F : 123.0F;
        const std::array<SDL_FRect, 4U> source{{
            {0, 0, 158, 5}, {0, height - 5.0F, 158, 5},
            {0, 5, 5, height - 10.0F}, {153, 5, 5, height - 10.0F}}};
        for (const auto& strip : source) {
            const SDL_FRect destination{strip.x + 7.0F, strip.y + top_y,
                                        strip.w, strip.h};
            (void)SDL_RenderTexture(renderer, driver_list_artwork[drivers_panel ? 0U : 1U],
                                    &strip, &destination);
        }
    }
    for (std::size_t i = 0; i < controls.size(); ++i) {
        if (controls[i].action == FrontendAction::options_volume_set) continue;
        if (driver_list && i < 8U) {
            const auto& row = controls[i];
            if (control_is_selected(state, row)) {
                fill(renderer, row.bounds, SDL_Color{165, 0, 0, 255});
            }
            fill(renderer, {row.bounds.x, row.bounds.y + row.bounds.h,
                            row.bounds.w, 1.0F}, SDL_Color{66, 65, 66, 255});
            draw_text(renderer, font, row.label,
                      static_cast<int>(row.bounds.x) + 7,
                      static_cast<int>(row.bounds.y),
                      SDL_Color{255, 255, 255, 255});
            continue;
        }
        const bool selected_row =
            (state.screen == FrontendScreen::drivers ||
             state.screen == FrontendScreen::driver_picker) &&
            controls[i].action != FrontendAction::open_new_driver &&
            controls[i].action != FrontendAction::open_driver_configuration &&
            controls[i].action != FrontendAction::open_driver_delete_confirmation &&
            controls[i].action != FrontendAction::close_panel;
        const bool dark_last =
            (state.screen == FrontendScreen::course_selector &&
             controls[i].action == FrontendAction::confirm_selected_course) ||
            (i + 1U == controls.size() &&
            (state.screen == FrontendScreen::main_menu ||
             state.screen == FrontendScreen::drivers ||
             state.screen == FrontendScreen::driver_picker ||
             state.screen == FrontendScreen::options));
        const bool options_checkbox =
            (state.screen == FrontendScreen::options ||
             state.screen == FrontendScreen::championship_options_menu) && i < 4U;
        const bool checkbox_selected = control_is_selected(state, controls[i]);
        const bool course_arrow = state.screen == FrontendScreen::course_selector && i < 4U;
        draw_button(renderer, font, controls[i], static_cast<int>(i) == focused,
                    checkbox_selected && !options_checkbox, selected_row &&
                        control_is_selected(state, controls[i]),
                    course_arrow ? special_button_artwork :
                    (controls[i].bounds.w > 10.0F && controls[i].label != "<" &&
                            controls[i].label != ">" && controls[i].label != "<<" &&
                            controls[i].label != ">>"
                        ? button_artwork[dark_last ? 1U : 0U] : nullptr), course_arrow);
        if (options_checkbox) {
            const SDL_FRect indicator{controls[i].bounds.x + 6.0F,
                                      controls[i].bounds.y + 6.0F, 12.0F, 12.0F};
            (void)SDL_RenderTexture(renderer, slider_artwork[checkbox_selected ? 4U : 3U],
                                    nullptr, &indicator);
        }
    }
    if (capture) capture_rendered_frame(renderer, *capture);
    if (!SDL_RenderPresent(renderer)) {
        throw std::runtime_error("could not present native frontend: " +
                                 std::string(SDL_GetError()));
    }
}

void present_canvas(SDL_Renderer* renderer, SDL_Texture* texture,
                    const render::FrontendCanvas& canvas,
                    const std::optional<std::filesystem::path>& capture) {
    if (!SDL_UpdateTexture(texture, nullptr, canvas.pixels().data(),
                           logical_width *
                               static_cast<int>(sizeof(std::uint16_t))) ||
        !SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) ||
        !SDL_RenderClear(renderer) ||
        !SDL_RenderTexture(renderer, texture, nullptr, nullptr)) {
        throw std::runtime_error("could not draw composed frontend screen: " +
                                 std::string(SDL_GetError()));
    }
    if (capture) capture_rendered_frame(renderer, *capture);
    if (!SDL_RenderPresent(renderer)) {
        throw std::runtime_error("could not present native frontend: " +
                                 std::string(SDL_GetError()));
    }
}

enum class IntroPlaybackResult { completed, skipped, quit };

[[nodiscard]] IntroPlaybackResult play_native_intro(
    SDL_Renderer* renderer, platform::SdlAudioBackend& audio_backend,
    std::span<const std::byte> media, const formats::MsdContainer& container,
    std::uint8_t volume,
    const std::optional<std::filesystem::path>& single_capture,
    const std::optional<std::filesystem::path>& capture_sequence_directory,
    std::size_t& capture_sequence_index) {
    std::vector<audio::AudioClip> audio_clips;
    audio_clips.reserve(container.chunks.size());
    for (const auto& chunk : container.chunks) {
        const auto pcm = media.subspan(chunk.second_offset, chunk.second_size);
        auto clip = audio::decode_pcm_s16le(pcm, 22'050U, 2U);
        if (!clip) {
            throw std::runtime_error("intro audio payload is not aligned stereo PCM");
        }
        audio_clips.push_back(std::move(*clip));
    }

    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                          SDL_TEXTUREACCESS_STREAMING,
                          formats::msd_intro_width, formats::msd_intro_height),
        SDL_DestroyTexture);
    if (!texture) {
        throw std::runtime_error("could not create intro frame texture: " +
                                 std::string(SDL_GetError()));
    }
    (void)SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);

    struct ClearAudioOnExit {
        platform::SdlAudioBackend& backend;
        ~ClearAudioOnExit() { backend.clear(); }
    } clear_audio{audio_backend};

    constexpr auto frame_duration = std::chrono::milliseconds(50);
    auto next_frame = std::chrono::steady_clock::now();
    std::size_t frame_index = 0U;
    SDL_Event event;
    for (std::size_t chunk_index = 0U; chunk_index < container.chunks.size();
         ++chunk_index) {
        const auto& chunk = container.chunks[chunk_index];
        const auto chunk_deadline = std::chrono::steady_clock::now() +
                                    std::chrono::seconds(1);
        const auto video = media.subspan(chunk.first_offset, chunk.first_size);
        const auto parsed_frames = formats::parse_msd_frames(video);
        const auto* frames =
            std::get_if<std::vector<formats::MsdFrame>>(&parsed_frames);
        if (frames == nullptr || frames->empty()) {
            throw std::runtime_error("intro video record has invalid frame framing");
        }

        if (audio_backend.available()) {
            (void)audio_backend.play(
                audio_clips[chunk_index],
                audio::AudioMixer::Parameters{
                    static_cast<float>(volume) / 255.0F, 0.0F, 1.0F, 32, false});
        }

        for (const auto& frame : *frames) {
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT ||
                    event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    return IntroPlaybackResult::quit;
                }
                if ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) ||
                    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    return IntroPlaybackResult::skipped;
                }
            }

            const auto encoded_frame = video.subspan(frame.offset, frame.size);
            const auto decoded = formats::decode_msd_intro_frame(encoded_frame);
            const auto* image = std::get_if<formats::MsdDecodedFrame>(&decoded);
            if (image == nullptr) {
                throw std::runtime_error("intro frame decode failed at frame " +
                                         std::to_string(frame_index));
            }
            if (!SDL_UpdateTexture(
                    texture.get(), nullptr, image->rgb565.data(),
                    static_cast<int>(image->width * sizeof(std::uint16_t)))) {
                throw std::runtime_error("could not upload intro frame: " +
                                         std::string(SDL_GetError()));
            }
            if (!SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) ||
                !SDL_RenderClear(renderer)) {
                throw std::runtime_error("could not clear intro frame: " +
                                         std::string(SDL_GetError()));
            }
            const SDL_FRect destination{
                0.0F, 72.0F, 640.0F, 336.0F};
            if (!SDL_RenderTexture(renderer, texture.get(), nullptr, &destination)) {
                throw std::runtime_error("could not draw intro frame: " +
                                         std::string(SDL_GetError()));
            }
            if (frame_index == 0U) {
                if (capture_sequence_directory) {
                    const auto path = *capture_sequence_directory /
                        ("frontend-" + std::to_string(capture_sequence_index++) +
                         ".bmp");
                    capture_rendered_frame(renderer, path);
                } else if (single_capture) {
                    capture_rendered_frame(renderer, *single_capture);
                }
            }
            if (!SDL_RenderPresent(renderer)) {
                throw std::runtime_error("could not present intro frame: " +
                                         std::string(SDL_GetError()));
            }
            ++frame_index;
            if (single_capture) return IntroPlaybackResult::completed;

            next_frame += frame_duration;
            while (true) {
                while (SDL_PollEvent(&event)) {
                    if (event.type == SDL_EVENT_QUIT ||
                        event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                        return IntroPlaybackResult::quit;
                    }
                    if ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) ||
                        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                        return IntroPlaybackResult::skipped;
                    }
                }
                const auto remaining = next_frame - std::chrono::steady_clock::now();
                if (remaining <= std::chrono::steady_clock::duration::zero()) break;
                const auto remaining_ms =
                    std::chrono::duration_cast<std::chrono::milliseconds>(remaining).count();
                const auto delay_ms = static_cast<Uint32>(
                    std::clamp<std::int64_t>(remaining_ms, 1, 5));
                SDL_Delay(delay_ms);
            }
        }

        // Each paired entry-358 PCM payload is one second. The final video
        // record has only ten frames, so retain its last image for the rest of
        // that audio interval instead of cutting the final half-second short.
        while (true) {
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT ||
                    event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    return IntroPlaybackResult::quit;
                }
                if ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) ||
                    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    return IntroPlaybackResult::skipped;
                }
            }
            const auto remaining = chunk_deadline - std::chrono::steady_clock::now();
            if (remaining <= std::chrono::steady_clock::duration::zero()) break;
            const auto remaining_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(remaining).count();
            SDL_Delay(static_cast<Uint32>(std::clamp<std::int64_t>(remaining_ms, 1, 5)));
        }
    }
    return IntroPlaybackResult::completed;
}

[[nodiscard]] FrontendAction escape_action(FrontendScreen screen) noexcept {
    switch (screen) {
    case FrontendScreen::driver_picker: return FrontendAction::cancel_driver_picker;
    case FrontendScreen::single_player_setup:
        return FrontendAction::cancel_single_player_setup;
    case FrontendScreen::driver_name_editor:
        return FrontendAction::cancel_driver_name;
    case FrontendScreen::course_selector:
        return FrontendAction::cancel_course_selector;
    default: return FrontendAction::close_panel;
    }
}

[[nodiscard]] int run_race(const std::filesystem::path& dat_path,
                           const std::filesystem::path& system_font8_path,
                           std::size_t course, std::size_t vehicle,
                           FrontendRaceRecord& record) {
    std::vector<std::string> arguments{
        "mini-car-racing", "--dat", dat_path.string(), "--font8",
        system_font8_path.string(), "--drive", "--time-trial",
        "--frontend-session", "--size", "640", "480", "--course",
        std::to_string(course), "--model", std::to_string(vehicle),
        "--variant", "8"};
    std::vector<char*> argv;
    argv.reserve(arguments.size());
    for (auto& argument : arguments) argv.push_back(argument.data());
    return run_native_race_viewer(static_cast<int>(argv.size()), argv.data(),
                                  &record);
}

}  // namespace

int run_native_frontend(const std::filesystem::path& dat_path,
                        const std::filesystem::path& system_font8_path) {
    const auto [index, encoded_background] = load_main_menu_image(dat_path);
    (void)index;
    const auto decoded_background = formats::decode_asphalt_duell_frontend_image(
        encoded_background);
    const auto* background = std::get_if<formats::FrontendImage>(&decoded_background);
    if (background == nullptr || background->width != logical_width ||
        background->height != logical_height) {
        throw std::runtime_error("DAT resource 140 is not a supported 640x480 scene");
    }
    // Resource assignments are based on English capture pixel comparisons;
    // overlays, live previews, and unmatched states remain separate work.
    std::array<formats::FrontendImage, scene_resource_ids.size()> scenes{};
    scenes[0] = *background;
    for (std::size_t i = 1; i < scenes.size(); ++i) {
        scenes[i] = load_frontend_scene(dat_path, scene_resource_ids[i]);
    }
    constexpr std::size_t button_width = 112U, button_height = 23U;
    std::array<std::vector<std::uint16_t>, 2U> button_pixels;
    for (std::size_t bank = 0; bank < button_pixels.size(); ++bank) {
        const auto button_bytes = load_dat_resource(dat_path, bank == 0 ? 111U : 113U,
                                                    64U * 1024U);
        if (button_bytes.size() != button_width * button_height * 3U) {
            throw std::runtime_error("DAT button image has unexpected dimensions");
        }
        button_pixels[bank].resize(button_width * button_height);
        for (std::size_t i = 0; i < button_pixels[bank].size(); ++i) {
            const auto red = std::to_integer<std::uint16_t>(button_bytes[i * 3U]);
            const auto green = std::to_integer<std::uint16_t>(button_bytes[i * 3U + 1U]);
            const auto blue = std::to_integer<std::uint16_t>(button_bytes[i * 3U + 2U]);
            button_pixels[bank][i] = static_cast<std::uint16_t>(
                ((red >> 3U) << 11U) | ((green >> 2U) << 5U) | (blue >> 3U));
        }
    }
    // The original slider uses a 189x25 track and a 9x25 handle.
    std::array<std::vector<std::uint16_t>, 3U> slider_pixels;
    for (std::size_t bank = 0; bank < slider_pixels.size(); ++bank) {
        const std::size_t width = bank == 0 ? 189U : (bank == 1 ? 9U : 12U);
        const std::size_t height = bank == 2 ? 24U : 25U;
        const auto bytes = load_dat_resource(dat_path, 116U + bank, 64U * 1024U);
        if (bytes.size() != width * height * 3U) {
            throw std::runtime_error("DAT slider image has unexpected dimensions");
        }
        slider_pixels[bank].resize(width * height);
        for (std::size_t i = 0; i < slider_pixels[bank].size(); ++i) {
            const auto r = std::to_integer<std::uint16_t>(bytes[i * 3U]);
            const auto g = std::to_integer<std::uint16_t>(bytes[i * 3U + 1U]);
            const auto b = std::to_integer<std::uint16_t>(bytes[i * 3U + 2U]);
            slider_pixels[bank][i] = static_cast<std::uint16_t>(
                ((r >> 3U) << 11U) | ((g >> 2U) << 5U) | (b >> 3U));
        }
    }
    // Checkbox drawing (0x4466e8..0x44679e) takes the two 12x12
    // DAT 118 images and applies the mode-0 or mode-3 RGB565 filter.
    std::array<std::array<std::uint16_t, 144U>, 2U> checkbox_pixels{};
    for (std::size_t i = 0; i < 144U; ++i) {
        checkbox_pixels[0][i] = render::frontend_checkbox_tint_rgb565(
            slider_pixels[2][i], false);
        checkbox_pixels[1][i] = render::frontend_checkbox_tint_rgb565(
            slider_pixels[2][144U + i], true);
    }
    std::vector<std::uint16_t> slider_track(170U * 25U);
    for (std::size_t y = 0; y < 25U; ++y) {
        for (std::size_t x = 0; x < 170U; ++x) {
            const auto source_x = static_cast<std::size_t>(
                render::frontend_slider_source_x(static_cast<int>(x), 170));
            slider_track[y * 170U + x] = slider_pixels[0][y * 189U + source_x];
        }
    }
    // FUN_0044ed90 and FUN_0044edc0 read the pinned 7x5 course table at
    // VA 0x46cbb8: DAT 52..86 contain overlays and 103..108 landscapes.
    constexpr std::array<std::size_t, 35U> course_background_ids{{
        103, 106, 106, 103, 106, 105, 103, 106, 108, 105,
        106, 108, 106, 104, 103, 104, 103, 104, 108, 108,
        106, 104, 103, 104, 105, 104, 104, 105, 103, 103,
        105, 104, 104, 106, 108}};
    std::array<formats::FrontendImage, 6U> course_backgrounds{};
    for (std::size_t i = 0; i < course_backgrounds.size(); ++i) {
        const auto encoded = load_dat_resource(dat_path, 103U + i, 128U * 1024U);
        const auto decoded = formats::decode_asphalt_duell_frontend_image(encoded);
        const auto* image = std::get_if<formats::FrontendImage>(&decoded);
        if (image == nullptr || image->width != 256U || image->height != 128U) {
            throw std::runtime_error("DAT course background has unexpected dimensions");
        }
        course_backgrounds[i] = *image;
    }
    std::array<render::FrontendCourseSprite, 35U> course_sprites{};
    for (std::size_t i = 0; i < course_sprites.size(); ++i) {
        const auto encoded = load_dat_resource(dat_path, 52U + i, 128U * 1024U);
        auto sprite = render::decode_frontend_course_sprite(encoded);
        if (!sprite) throw std::runtime_error("DAT course preview sprite is invalid");
        course_sprites[i] = std::move(*sprite);
    }
    const auto special_encoded = load_dat_resource(dat_path, 120U, 64U * 1024U);
    const auto special_decoded = formats::decode_asphalt_duell_frontend_image(special_encoded);
    const auto* special_image = std::get_if<formats::FrontendImage>(&special_decoded);
    if (special_image == nullptr || special_image->width != 57U || special_image->height != 31U) {
        throw std::runtime_error("DAT special button image has unexpected dimensions");
    }
    const auto list_frame_bytes = load_dat_resource(dat_path, 114U, 64U * 1024U);
    if (list_frame_bytes.size() != 200U * 20U * 3U) {
        throw std::runtime_error("DAT list frame has unexpected dimensions");
    }
    std::array<std::uint16_t, 200U * 20U> list_frame_source{};
    for (std::size_t i = 0; i < list_frame_source.size(); ++i) {
        const auto r = std::to_integer<std::uint16_t>(list_frame_bytes[i * 3U]);
        const auto g = std::to_integer<std::uint16_t>(list_frame_bytes[i * 3U + 1U]);
        const auto b = std::to_integer<std::uint16_t>(list_frame_bytes[i * 3U + 2U]);
        list_frame_source[i] = static_cast<std::uint16_t>(
            ((r >> 3U) << 11U) | ((g >> 2U) << 5U) | (b >> 3U));
    }
    std::array<std::vector<std::uint16_t>, 2U> driver_frames;
    for (std::size_t bank = 0; bank < driver_frames.size(); ++bank) {
        const int height = bank == 0 ? 187 : 173;
        driver_frames[bank].resize(158U * static_cast<std::size_t>(height));
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < 158; ++x) {
                const int source_index = render::frontend_list_frame_source_index(x, y, 158, height);
                if (source_index >= 0) {
                    driver_frames[bank][static_cast<std::size_t>(y * 158 + x)] =
                        list_frame_source[static_cast<std::size_t>(source_index)];
                }
            }
        }
    }
    const auto window_bytes = load_dat_resource(dat_path, 110U, 128U * 1024U);
    constexpr std::size_t window_width = 604U, window_height = 42U;
    if (window_bytes.size() != window_width * window_height * 3U) {
        throw std::runtime_error("DAT resource 110 has unexpected window dimensions");
    }
    std::vector<std::uint16_t> window_pixels(window_width * window_height);
    for (std::size_t i = 0; i < window_pixels.size(); ++i) {
        const auto r = std::to_integer<std::uint16_t>(window_bytes[i * 3U]);
        const auto g = std::to_integer<std::uint16_t>(window_bytes[i * 3U + 1U]);
        const auto b = std::to_integer<std::uint16_t>(window_bytes[i * 3U + 2U]);
        window_pixels[i] = static_cast<std::uint16_t>(
            ((r >> 3U) << 11U) | ((g >> 2U) << 5U) | (b >> 3U));
    }
    std::array<std::uint16_t, 14U * 361U> window_side_pixels{};
    for (std::size_t y = 0; y < 361U; ++y) {
        const std::size_t source_x = y * 424U / 347U;
        for (std::size_t x = 0; x < 14U; ++x) {
            window_side_pixels[y * 14U + x] =
                window_pixels[(28U + x) * window_width + source_x];
        }
    }
    const auto font_bytes = read_file(system_font8_path, 64U * 1024U);
    const auto decoded_font = formats::decode_system_font(font_bytes);
    if (!decoded_font) {
        throw std::runtime_error("could not decode native system font: " +
                                 system_font8_path.string());
    }
    // English-reference hooks identify raw PCM resources 192 (focus) and 193
    // (activate). Keep decoded clips alive for every voice using them.
    const auto hover_sound = load_frontend_sound(dat_path, 192U);
    const auto activate_sound = load_frontend_sound(dat_path, 193U);
    const auto intro_media = load_dat_resource(dat_path, 358U,
                                               128U * 1024U * 1024U);
    const auto parsed_intro = formats::parse_msd_container(intro_media);
    const auto* intro_container =
        std::get_if<formats::MsdContainer>(&parsed_intro);
    if (intro_container == nullptr || intro_container->chunks.empty()) {
        throw std::runtime_error("English intro resource 358 has invalid MSD0 framing");
    }

    FrontendNavigationState state;
    bool running = true;
    bool intro_pending = true;
    std::size_t capture_sequence_index = 0U;
    while (running) {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            throw std::runtime_error("SDL video initialization failed: " +
                                     std::string(SDL_GetError()));
        }
        SDL_Window* window = SDL_CreateWindow(
            "Asphalt Duell", logical_width, logical_height, 0U);
        if (window == nullptr) {
            SDL_Quit();
            throw std::runtime_error("could not create frontend window: " +
                                     std::string(SDL_GetError()));
        }
        SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
        if (renderer == nullptr) {
            SDL_DestroyWindow(window);
            SDL_Quit();
            throw std::runtime_error("could not create frontend renderer: " +
                                     std::string(SDL_GetError()));
        }
        if (!SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND)) {
            SDL_DestroyRenderer(renderer);
            SDL_DestroyWindow(window);
            SDL_Quit();
            throw std::runtime_error("could not enable frontend alpha drawing: " +
                                     std::string(SDL_GetError()));
        }
        if (!SDL_SetRenderLogicalPresentation(
                renderer, logical_width, logical_height,
                SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
            SDL_DestroyRenderer(renderer);
            SDL_DestroyWindow(window);
            SDL_Quit();
            throw std::runtime_error("could not set 640x480 frontend canvas: " +
                                     std::string(SDL_GetError()));
        }
        std::array<SDL_Texture*, scene_resource_ids.size()> textures{};
        std::array<SDL_Texture*, scene_resource_ids.size()> tinted_textures{};
        bool textures_ready = true;
        for (std::size_t i = 0U; i < textures.size(); ++i) {
            textures[i] = SDL_CreateTexture(
                renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC,
                logical_width, logical_height);
            if (textures[i] == nullptr) {
                textures_ready = false;
                break;
            }
            (void)SDL_SetTextureScaleMode(textures[i], SDL_SCALEMODE_NEAREST);
            if (!SDL_UpdateTexture(
                    textures[i], nullptr, scenes[i].rgb565.data(),
                    logical_width * static_cast<int>(sizeof(std::uint16_t)))) {
                textures_ready = false;
                break;
            }
            std::vector<std::uint16_t> tinted(scenes[i].rgb565.size());
            for (std::size_t pixel = 0; pixel < tinted.size(); ++pixel) {
                tinted[pixel] = render::frontend_panel_tint_rgb565(scenes[i].rgb565[pixel]);
            }
            tinted_textures[i] = SDL_CreateTexture(
                renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC,
                logical_width, logical_height);
            if (tinted_textures[i] == nullptr ||
                !SDL_SetTextureScaleMode(tinted_textures[i], SDL_SCALEMODE_NEAREST) ||
                !SDL_UpdateTexture(tinted_textures[i], nullptr, tinted.data(),
                                   logical_width * static_cast<int>(sizeof(std::uint16_t)))) {
                textures_ready = false;
                break;
            }
        }
        std::array<SDL_Texture*, 2U> button_textures{};
        for (std::size_t i = 0; i < button_textures.size(); ++i) {
            button_textures[i] = SDL_CreateTexture(
                renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC,
                static_cast<int>(button_width), static_cast<int>(button_height));
            if (button_textures[i] == nullptr ||
                !SDL_SetTextureScaleMode(button_textures[i], SDL_SCALEMODE_NEAREST) ||
                !SDL_UpdateTexture(button_textures[i], nullptr, button_pixels[i].data(),
                                   static_cast<int>(button_width * sizeof(std::uint16_t)))) {
                textures_ready = false;
            }
        }
        SDL_Texture* course_background_texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, 256, 128);
        if (course_background_texture == nullptr ||
            !SDL_SetTextureScaleMode(course_background_texture, SDL_SCALEMODE_NEAREST) ||
            !SDL_UpdateTexture(course_background_texture, nullptr, course_backgrounds[0].rgb565.data(), 256 * 2)) {
            textures_ready = false;
        }
        SDL_Texture* special_button_texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, 57, 31);
        if (special_button_texture == nullptr ||
            !SDL_SetTextureScaleMode(special_button_texture, SDL_SCALEMODE_NEAREST) ||
            !SDL_UpdateTexture(special_button_texture, nullptr, special_image->rgb565.data(), 57 * 2)) {
            textures_ready = false;
        }
        std::array<SDL_Texture*, 5U> slider_textures{};
        for (std::size_t i = 0; i < slider_textures.size(); ++i) {
            const int width = i == 0 ? 170 : (i == 1 ? 9 : 12);
            const int height = i >= 2 ? 12 : 25;
            const auto* pixels = i == 0 ? slider_track.data() :
                (i < 3 ? slider_pixels[i].data() : checkbox_pixels[i - 3U].data());
            slider_textures[i] = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                                                   SDL_TEXTUREACCESS_STATIC, width, height);
            if (slider_textures[i] == nullptr ||
                !SDL_SetTextureScaleMode(slider_textures[i], SDL_SCALEMODE_NEAREST) ||
                !SDL_UpdateTexture(slider_textures[i], nullptr, pixels, width * 2)) {
                textures_ready = false;
            }
        }
        std::array<SDL_Texture*, 2U> driver_frame_textures{};
        for (std::size_t bank = 0; bank < driver_frame_textures.size(); ++bank) {
            const int height = bank == 0 ? 187 : 173;
            driver_frame_textures[bank] = SDL_CreateTexture(
                renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, 158, height);
            if (driver_frame_textures[bank] == nullptr ||
                !SDL_SetTextureScaleMode(driver_frame_textures[bank], SDL_SCALEMODE_NEAREST) ||
                !SDL_UpdateTexture(driver_frame_textures[bank], nullptr,
                                   driver_frames[bank].data(), 158 * 2)) {
                textures_ready = false;
            }
        }
        SDL_Texture* window_texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, 604, 42);
        SDL_Texture* window_side_texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, 14, 361);
        if (window_texture == nullptr || window_side_texture == nullptr ||
            !SDL_SetTextureScaleMode(window_texture, SDL_SCALEMODE_NEAREST) ||
            !SDL_SetTextureScaleMode(window_side_texture, SDL_SCALEMODE_NEAREST) ||
            !SDL_UpdateTexture(window_texture, nullptr, window_pixels.data(), 604 * 2) ||
            !SDL_UpdateTexture(window_side_texture, nullptr, window_side_pixels.data(), 14 * 2)) {
            textures_ready = false;
        }
        if (!textures_ready) {
            SDL_DestroyTexture(window_texture);
            SDL_DestroyTexture(window_side_texture);
            for (auto* texture : driver_frame_textures) SDL_DestroyTexture(texture);
            SDL_DestroyTexture(special_button_texture);
            SDL_DestroyTexture(course_background_texture);
            for (auto* texture : button_textures) SDL_DestroyTexture(texture);
            for (auto* texture : slider_textures) SDL_DestroyTexture(texture);
            for (auto* item : textures) SDL_DestroyTexture(item);
            for (auto* item : tinted_textures) SDL_DestroyTexture(item);
            SDL_DestroyRenderer(renderer);
            SDL_DestroyWindow(window);
            SDL_Quit();
            throw std::runtime_error("could not prepare native frontend scenes: " +
                                     std::string(SDL_GetError()));
        }
        auto audio_backend = std::make_unique<platform::SdlAudioBackend>();

        bool window_open = true;
        bool launch_race = false;
        bool quit_process = false;
        int focused = -1;
        FrontendScreen last_drawn_screen = state.screen;
        bool text_input_active = false;
        bool volume_dragging = false;
        std::unique_ptr<NativeVehiclePreview> vehicle_preview;
        SDL_Texture* vehicle_preview_texture = nullptr;
        // Screens composed in software from template widgets.
        render::FrontendCanvas canvas;
        std::vector<std::uint16_t> course_preview_pixels;
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>
            canvas_texture(SDL_CreateTexture(
                               renderer, SDL_PIXELFORMAT_RGB565,
                               SDL_TEXTUREACCESS_STREAMING, logical_width,
                               logical_height),
                           SDL_DestroyTexture);
        if (!canvas_texture ||
            !SDL_SetTextureScaleMode(canvas_texture.get(),
                                     SDL_SCALEMODE_NEAREST)) {
            throw std::runtime_error("could not create frontend canvas texture");
        }
        auto preview_epoch = std::chrono::steady_clock::now();
        auto preview_course = state.selected_course;
        const char* capture_env = std::getenv("MCR_FRONTEND_CAPTURE");
        bool capture_requested = capture_env != nullptr && *capture_env != '\0';
        const char* capture_sequence_env =
            std::getenv("MCR_FRONTEND_CAPTURE_SEQUENCE");
        const bool capture_sequence = capture_sequence_env != nullptr &&
                                      *capture_sequence_env != '\0';
        const auto play_sound = [&](const audio::AudioClip& clip) {
            if (audio_backend && audio_backend->available()) {
                (void)audio_backend->play(
                    clip, audio::AudioMixer::Parameters{
                              static_cast<float>((state.screen == FrontendScreen::options ||
                                                  state.screen == FrontendScreen::championship_options_menu)
                                  ? state.pending_sound_volume : state.sound_volume) /
                                  255.0F,
                              0.0F, 1.0F, 8, false});
            }
        };
        const auto activate_control = [&](const UiControl& control,
                                          std::optional<float> pointer_x) {
            if (!control.enabled) return;
            if (control.action == FrontendAction::options_volume_set) {
                if (pointer_x) {
                    const float relative = std::clamp(
                        (*pointer_x - control.bounds.x - 23.0F) /
                            std::max(1.0F, control.bounds.w - 48.0F),
                        0.0F, 1.0F);
                    const auto volume = static_cast<std::uint8_t>(
                        std::lround(relative * 255.0F));
                    (void)set_frontend_sound_volume(state, volume);
                }
                return;
            }
            if (control.action == FrontendAction::capture_driver_binding &&
                control.binding_index && *control.binding_index <
                    state.driver_bindings.size()) {
                state.binding_capture_index = static_cast<std::uint8_t>(
                    *control.binding_index);
            }
            FrontendTransitionResult transition;
            if (control.selection_action) {
                transition = apply_frontend_action(state,
                                                   *control.selection_action);
            } else {
                transition = apply_frontend_action(state, control.action);
                launch_race = transition.effect == FrontendEffect::launch_time_trial;
                quit_process = transition.effect == FrontendEffect::quit_application;
            }
            if (transition.status == FrontendTransitionStatus::selection_updated ||
                (transition.status == FrontendTransitionStatus::transitioned &&
                 !is_frontend_cancel_action(control.action))) {
                play_sound(activate_sound);
            }
        };
        auto draw = [&] {
            if (state.screen != last_drawn_screen) {
                focused = -1;
                // Template default buttons start focused (art 113).
                if (state.screen == FrontendScreen::course_selector) {
                    const auto initial = controls_for(state);
                    for (std::size_t i = 0; i < initial.size(); ++i) {
                        if (initial[i].action ==
                            FrontendAction::confirm_selected_course) {
                            focused = static_cast<int>(i);
                        }
                    }
                }
                last_drawn_screen = state.screen;
                preview_epoch = std::chrono::steady_clock::now();
            }
            const bool showing_vehicle = state.screen == FrontendScreen::vehicle_selector ||
                                         state.screen == FrontendScreen::championship_car_selector;
            if (showing_vehicle) {
                if (!vehicle_preview) vehicle_preview = std::make_unique<NativeVehiclePreview>(dat_path);
                if (vehicle_preview_texture == nullptr) {
                    vehicle_preview_texture = SDL_CreateTexture(
                        renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                        NativeVehiclePreview::width, NativeVehiclePreview::height);
                    if (vehicle_preview_texture == nullptr) {
                        throw std::runtime_error("could not create vehicle preview texture");
                    }
                    (void)SDL_SetTextureScaleMode(vehicle_preview_texture, SDL_SCALEMODE_NEAREST);
                }
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - preview_epoch).count();
                const auto pixels = vehicle_preview->frame(
                    state.selected_vehicle, 90.0 + 2.0 * static_cast<double>(elapsed / 50));
                if (!SDL_UpdateTexture(vehicle_preview_texture, nullptr, pixels.data(),
                                       NativeVehiclePreview::width * 4)) {
                    throw std::runtime_error("could not update vehicle preview texture");
                }
            }
            if (state.screen == FrontendScreen::course_selector &&
                state.selected_course < course_sprites.size()) {
                if (preview_course != state.selected_course) {
                    preview_course = state.selected_course;
                    preview_epoch = std::chrono::steady_clock::now();
                }
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - preview_epoch).count();
                const auto ticks = static_cast<unsigned>(elapsed / 50);
                unsigned phase = (ticks * 2U) & 255U;
                bool reverse = ((ticks / 128U) % 2U) == 0U;
                // Deterministic diagnostic checkpoint for phase-aligned comparisons.
                if (const char* fixed = std::getenv("MCR_FRONTEND_PREVIEW_PHASE")) {
                    char* end = nullptr;
                    const long parsed = std::strtol(fixed, &end, 10);
                    if (end != fixed && *end == '\0' && parsed >= 0 && parsed <= 255) {
                        phase = static_cast<unsigned>(parsed);
                        reverse = true;
                    }
                }
                auto pixels = course_backgrounds[course_background_ids[state.selected_course] - 103U].rgb565;
                render::overlay_frontend_course_sprite(pixels, course_sprites[state.selected_course],
                                                      phase, reverse);
                course_preview_pixels.assign(pixels.begin(), pixels.end());
            }
            const bool needs_text = state.screen == FrontendScreen::driver_name_editor ||
                                    state.screen == FrontendScreen::first_run_name_editor;
            if (needs_text && !text_input_active) {
                (void)SDL_StartTextInput(window);
                text_input_active = true;
            } else if (!needs_text && text_input_active) {
                (void)SDL_StopTextInput(window);
                text_input_active = false;
            }
            const auto controls = controls_for(state);
            if (controls.empty()) focused = -1;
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
            if (frontend_screen_is_composed(state.screen)) {
                std::vector<FrontendWidget> widgets;
                for (std::size_t i = 0; i < controls.size(); ++i) {
                    const auto& control = controls[i];
                    const bool arrow = control.label == "<" ||
                        control.label == ">" || control.label == "<<" ||
                        control.label == ">>";
                    widgets.push_back(
                        {control.label,
                         {static_cast<int>(control.bounds.x),
                          static_cast<int>(control.bounds.y),
                          static_cast<int>(control.bounds.w),
                          static_cast<int>(control.bounds.h)},
                         arrow ? FrontendWidgetKind::arrow
                               : FrontendWidgetKind::button,
                         static_cast<int>(i) == focused});
                }
                FrontendComposeAssets assets;
                assets.scene = scenes[scene_index_for_screen(state)].rgb565;
                assets.widgets = {button_pixels[0], button_pixels[1],
                                  list_frame_source};
                assets.arrow = special_image->rgb565;
                assets.course_preview = course_preview_pixels;
                assets.font = &*decoded_font;
                compose_frontend_screen(canvas, assets, state, widgets);
                present_canvas(renderer, canvas_texture.get(), canvas,
                               capture_path);
            } else {
                draw_screen(renderer, textures, tinted_textures, button_textures, special_button_texture, course_background_texture,
                            slider_textures, window_texture,
                            window_side_texture, driver_frame_textures,
                            showing_vehicle ? vehicle_preview_texture : nullptr,
                            *decoded_font, state, focused,
                            capture_path);
            }
            if (const char* log_path = std::getenv("MCR_FRONTEND_STATE_LOG");
                log_path != nullptr && *log_path != '\0') {
                std::ofstream log(log_path, std::ios::app);
                if (!log) throw std::runtime_error("could not open frontend state log");
                log << screen_name(state.screen) << ' '
                    << static_cast<unsigned>(state.selected_driver_slot) << ' '
                    << static_cast<unsigned>(state.selected_vehicle) << ' '
                    << static_cast<unsigned>(state.selected_course) << ' '
                    << static_cast<unsigned>(state.single_player_choice) << '\n';
                if (!log) throw std::runtime_error("could not write frontend state log");
            }
            capture_requested = false;
        };
        if (intro_pending) {
            std::optional<std::filesystem::path> intro_capture;
            if (capture_env != nullptr && *capture_env != '\0') {
                intro_capture = capture_env;
            }
            std::optional<std::filesystem::path> intro_capture_sequence;
            if (capture_sequence) intro_capture_sequence = capture_sequence_env;
            const auto result = play_native_intro(
                renderer, *audio_backend, intro_media, *intro_container,
                state.sound_volume, intro_capture, intro_capture_sequence,
                capture_sequence_index);
            intro_pending = false;
            if (result == IntroPlaybackResult::quit) {
                window_open = false;
                running = false;
            } else if (!capture_sequence && intro_capture) {
                // Single-frame capture mode records the actual first-run screen
                // and exits without replacing it with the following menu.
                window_open = false;
                running = false;
            }
        }
        if (window_open) draw();
        if (window_open && !capture_sequence && !capture_requested &&
            capture_env != nullptr && *capture_env != '\0') {
            window_open = false;
            running = false;
        }
        while (window_open) {
            SDL_Event event;
            const bool showing_preview = state.screen == FrontendScreen::vehicle_selector ||
                                         state.screen == FrontendScreen::championship_car_selector ||
                                         state.screen == FrontendScreen::course_selector;
            if (!SDL_WaitEventTimeout(&event, showing_preview ? 50 : 250)) {
                if (showing_preview) draw();
                continue;
            }
            bool redraw = false;
            if (event.type == SDL_EVENT_QUIT) {
                window_open = false;
                running = false;
                break;
            }
            if (event.type == SDL_EVENT_WINDOW_EXPOSED ||
                event.type == SDL_EVENT_WINDOW_RESIZED) {
                redraw = true;
            } else if (event.type == SDL_EVENT_TEXT_INPUT &&
                       (state.screen == FrontendScreen::driver_name_editor ||
                        state.screen == FrontendScreen::first_run_name_editor)) {
                for (const unsigned char character :
                     std::string_view(event.text.text)) {
                    if (character >= 32U && character <= 126U &&
                        state.edited_driver_name.size() < 15U) {
                        state.edited_driver_name.push_back(
                            static_cast<char>(character));
                    }
                }
                redraw = true;
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const auto controls = controls_for(state);
                if (state.binding_capture_index < state.driver_bindings.size()) {
                    state.driver_bindings[state.binding_capture_index] =
                        static_cast<std::uint16_t>(event.key.scancode);
                    state.binding_capture_index = 0xffU;
                    play_sound(activate_sound);
                    redraw = true;
                } else if ((state.screen == FrontendScreen::driver_name_editor ||
                            state.screen == FrontendScreen::first_run_name_editor) &&
                           event.key.key == SDLK_BACKSPACE) {
                    if (!state.edited_driver_name.empty()) {
                        state.edited_driver_name.pop_back();
                    }
                    redraw = true;
                } else if (event.key.key == SDLK_ESCAPE) {
                    const auto transition = apply_frontend_action(
                        state, escape_action(state.screen));
                    quit_process = transition.effect == FrontendEffect::quit_application;
                    redraw = true;
                } else if (event.key.key == SDLK_UP && !controls.empty()) {
                    focused = next_enabled_control(controls, focused, -1);
                    if (focused >= 0) play_sound(hover_sound);
                    redraw = true;
                } else if (event.key.key == SDLK_DOWN && !controls.empty()) {
                    focused = next_enabled_control(controls, focused, 1);
                    if (focused >= 0) play_sound(hover_sound);
                    redraw = true;
                } else if ((event.key.key == SDLK_LEFT ||
                            event.key.key == SDLK_RIGHT) &&
                           focused >= 0 &&
                           static_cast<std::size_t>(focused) < controls.size() &&
                           controls[static_cast<std::size_t>(focused)].action ==
                               FrontendAction::options_volume_set) {
                    (void)apply_frontend_action(
                        state, event.key.key == SDLK_LEFT
                                   ? FrontendAction::options_volume_lower
                                   : FrontendAction::options_volume_raise);
                    play_sound(hover_sound);
                    redraw = true;
                } else if ((event.key.key == SDLK_RETURN ||
                            event.key.key == SDLK_KP_ENTER ||
                            event.key.key == SDLK_SPACE) && !controls.empty()) {
                    if (focused < 0 ||
                        !controls[static_cast<std::size_t>(focused)].enabled) {
                        focused = next_enabled_control(controls, -1, 1);
                    }
                    if (focused >= 0) {
                        const auto& control = controls[static_cast<std::size_t>(focused)];
                        activate_control(control, std::nullopt);
                        redraw = true;
                    }
                }
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                (void)SDL_ConvertEventToRenderCoordinates(renderer, &event);
                const auto controls = controls_for(state);
                if (volume_dragging) {
                    const auto slider = std::find_if(
                        controls.begin(), controls.end(), [](const UiControl& control) {
                            return control.action == FrontendAction::options_volume_set;
                        });
                    if (slider != controls.end()) {
                        const float relative = std::clamp(
                            (event.motion.x - slider->bounds.x - 23.0F) /
                                std::max(1.0F, slider->bounds.w - 48.0F),
                            0.0F, 1.0F);
                        (void)set_frontend_sound_volume(
                            state, static_cast<std::uint8_t>(
                                std::lround(relative * 255.0F)));
                        redraw = true;
                    }
                }
                for (std::size_t i = 0; i < controls.size(); ++i) {
                    const auto& control = controls[i];
                    if (!control.enabled || event.motion.x < control.bounds.x ||
                        event.motion.y < control.bounds.y ||
                        event.motion.x >= control.bounds.x + control.bounds.w ||
                        event.motion.y >= control.bounds.y + control.bounds.h) {
                        continue;
                    }
                    if (focused != static_cast<int>(i)) {
                        focused = static_cast<int>(i);
                        play_sound(hover_sound);
                        redraw = true;
                    }
                    break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_LEFT) {
                (void)SDL_ConvertEventToRenderCoordinates(renderer, &event);
                const auto controls = controls_for(state);
                for (std::size_t i = 0; i < controls.size(); ++i) {
                    const auto& control = controls[i];
                    if (!control.enabled || event.button.x < control.bounds.x ||
                        event.button.y < control.bounds.y ||
                        event.button.x >= control.bounds.x + control.bounds.w ||
                        event.button.y >= control.bounds.y + control.bounds.h) {
                        continue;
                    }
                    focused = static_cast<int>(i);
                    if (control.action == FrontendAction::options_volume_set) {
                        volume_dragging = true;
                    }
                    activate_control(control, event.button.x);
                    redraw = true;
                    break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_LEFT) {
                volume_dragging = false;
            }
            if (redraw) draw();
            if (launch_race || quit_process) {
                window_open = false;
            }
        }
        for (auto* texture : textures) SDL_DestroyTexture(texture);
        for (auto* texture : tinted_textures) SDL_DestroyTexture(texture);
        for (auto* texture : button_textures) SDL_DestroyTexture(texture);
        SDL_DestroyTexture(special_button_texture);
        SDL_DestroyTexture(course_background_texture);
        for (auto* texture : slider_textures) SDL_DestroyTexture(texture);
        SDL_DestroyTexture(window_texture);
        SDL_DestroyTexture(window_side_texture);
        for (auto* texture : driver_frame_textures) SDL_DestroyTexture(texture);
        SDL_DestroyTexture(vehicle_preview_texture);
        vehicle_preview.reset();
        canvas_texture.reset();
        if (text_input_active) (void)SDL_StopTextInput(window);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        audio_backend.reset();
        SDL_Quit();

        if (quit_process || !running) break;
        if (launch_race) {
            const std::size_t course = state.selected_course;
            FrontendRaceRecord record;
            if (state.course_record_ticks.at(course) > 0) {
                record.best_ticks = state.course_record_ticks.at(course);
            }
            const int race_exit = run_race(dat_path, system_font8_path,
                                           course, state.selected_vehicle,
                                           record);
            if (record.improved && record.best_ticks) {
                state.course_record_ticks.at(course) = *record.best_ticks;
                state.course_record_drivers.at(course) =
                    state.driver_names.at(state.selected_driver_slot);
            }
            state.screen = FrontendScreen::time_trial_race;
            if (race_exit == native_race_frontend_cancelled) {
                (void)apply_frontend_action(
                    state, FrontendAction::escape_from_time_trial);
                (void)apply_frontend_action(
                    state, FrontendAction::pause_cancel_race);
            } else if (race_exit == native_race_frontend_finished) {
                (void)apply_frontend_action(
                    state, FrontendAction::finish_time_trial);
            } else {
                running = false;
            }
        }
    }
    return 0;
}

}  // namespace mcr::app

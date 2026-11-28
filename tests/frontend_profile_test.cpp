#include "mcr/app/frontend_profile.hpp"

#include <filesystem>

namespace {

using mcr::app::FrontendAction;
using mcr::app::FrontendNavigationState;
using mcr::app::FrontendScreen;
using mcr::formats::AsphaltDuellSaveFile;

bool check(bool condition) { return condition; }

}  // namespace

int main() {
    bool ok = true;

    for (std::uint32_t scancode = 0U; scancode < 256U; ++scancode) {
        const auto code = mcr::app::directinput_from_sdl_scancode(
            static_cast<std::uint16_t>(scancode));
        if (code)
            ok &= check(mcr::app::sdl_scancode_from_directinput(*code) ==
                        scancode);
    }

    // A default profile loads as an empty driver list.
    auto file = AsphaltDuellSaveFile::defaults(0U);
    FrontendNavigationState state;
    mcr::app::load_frontend_profile(file, state);
    ok &= check(state.driver_names[0].empty() && state.sound_volume == 255U);
    ok &= check(state.car_graphics_quality ==
                mcr::app::CarGraphicsQuality::good);

    // The default bindings are the same keys in both representations.
    ok &= check(file.add_driver("A").has_value());
    mcr::app::load_frontend_profile(file, state);
    ok &= check(state.driver_binding_sets[0] ==
                mcr::app::default_driver_bindings);
    const auto untouched = file.bytes();
    mcr::app::store_frontend_profile(state, file);
    // Only the pilot selection changes on an unmodified round trip.
    auto expected = file;
    ok &= check(file.selected_driver() == 0U);
    expected.select_driver(std::nullopt);
    ok &= check(expected.bytes() == untouched);

    state.driver_names = {"A", "B"};
    state.selected_driver_slot = 1U;
    state.driver_binding_sets[1][4] = 0x28U;  // Return for the fifth control.
    state.sound_volume = 128U;
    state.realistic_car_shadow = true;
    state.car_graphics_quality = mcr::app::CarGraphicsQuality::excellent;
    state.course_record_ticks[3] = 4770;
    state.course_record_drivers[3] = "B";
    mcr::app::store_frontend_profile(state, file);
    FrontendNavigationState reloaded;
    mcr::app::load_frontend_profile(file, reloaded);
    ok &= check(reloaded.driver_names == state.driver_names);
    ok &= check(reloaded.selected_driver_slot == 1U);
    ok &= check(reloaded.driver_binding_sets == state.driver_binding_sets);
    ok &= check(reloaded.driver_bindings == state.driver_binding_sets[1]);
    ok &= check(reloaded.sound_volume == 128U && file.volume() == 50U);
    ok &= check(reloaded.realistic_car_shadow);
    ok &= check(reloaded.car_graphics_quality == state.car_graphics_quality);
    ok &= check(reloaded.course_record_ticks == state.course_record_ticks);
    ok &= check(reloaded.course_record_drivers[3] == "B");

    // Deleting the first driver moves the second one and its controls down.
    reloaded.screen = FrontendScreen::driver_delete_confirmation;
    reloaded.deleted_driver_slot = 0U;
    static_cast<void>(mcr::app::apply_frontend_action(
        reloaded, FrontendAction::confirm_driver_delete_yes));
    ok &= check(reloaded.driver_names[0] == "B" &&
                reloaded.driver_names[1].empty());
    ok &= check(reloaded.driver_binding_sets[0][4] == 0x28U);
    mcr::app::store_frontend_profile(reloaded, file);
    ok &= check(file.driver_count() == 1U && file.driver_name(0U) == "B");

    // A cancelled new driver is kept with default controls.
    reloaded.screen = FrontendScreen::drivers;
    static_cast<void>(mcr::app::apply_frontend_action(
        reloaded, FrontendAction::open_new_driver));
    reloaded.edited_driver_name = "C";
    static_cast<void>(mcr::app::apply_frontend_action(
        reloaded, FrontendAction::save_driver_name));
    reloaded.driver_bindings[0] = 0x28U;
    static_cast<void>(mcr::app::apply_frontend_action(
        reloaded, FrontendAction::cancel_driver_configuration));
    static_cast<void>(mcr::app::apply_frontend_action(
        reloaded, FrontendAction::confirm_prompt_yes));  // Cancel changes?
    ok &= check(reloaded.driver_names[1] == "C");
    ok &= check(reloaded.driver_binding_sets[1] ==
                mcr::app::default_driver_bindings);

    // Local players 2 to 4 are header bytes +0xc..+0xe; an index is kept as
    // written even past the drivers.
    reloaded.other_player_slots = {1U, 0xffU, 5U};
    mcr::app::store_frontend_profile(reloaded, file);
    ok &= check(file.bytes()[0xcU] == std::byte{1} &&
                file.bytes()[0xdU] == std::byte{0xff} &&
                file.bytes()[0xeU] == std::byte{5});
    FrontendNavigationState players;
    mcr::app::load_frontend_profile(file, players);
    ok &= check(players.other_player_slots == reloaded.other_player_slots);

    // The emblem is record byte +0x7d and survives the round trip.
    ok &= check(file.emblem(0U) == 0xffU);
    reloaded.driver_emblems[0] = 4U;
    mcr::app::store_frontend_profile(reloaded, file);
    ok &= check(file.bytes()[0x330U + 0x7dU] == std::byte{4});
    mcr::app::FrontendNavigationState emblem_state;
    mcr::app::load_frontend_profile(file, emblem_state);
    ok &= check(emblem_state.driver_emblems[0] == 4U);

    const auto directory = std::filesystem::temp_directory_path() /
                           "mcr-frontend-profile-test";
    std::filesystem::remove_all(directory);
    const auto path = directory / "AsphaltDuell.ini";
    ok &= check(!mcr::app::read_frontend_profile(path));
    ok &= check(mcr::app::write_frontend_profile(path, file));
    const auto read = mcr::app::read_frontend_profile(path);
    ok &= check(read && read->bytes() == file.bytes());
    std::filesystem::remove_all(directory);

    return ok ? 0 : 1;
}

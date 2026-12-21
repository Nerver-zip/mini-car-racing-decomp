#include "mcr/app/frontend_profile.hpp"

#include "mcr/app/frontend_navigation.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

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

    // Deleting a driver keeps the stored pilot index, even when it then names
    // an empty record, through a save and reload.
    {
        auto kept_file = file;
        FrontendNavigationState kept = reloaded;
        kept.screen = FrontendScreen::driver_delete_confirmation;
        kept.deleted_driver_slot = 0U;
        static_cast<void>(mcr::app::apply_frontend_action(
            kept, FrontendAction::confirm_driver_delete_yes));
        ok &= check(kept.selected_driver_slot == 1U);
        mcr::app::store_frontend_profile(kept, kept_file);
        ok &= check(kept_file.driver_count() == 1U &&
                    kept_file.pilot_index() == 1U &&
                    !kept_file.selected_driver());
        FrontendNavigationState again;
        mcr::app::load_frontend_profile(kept_file, again);
        ok &= check(again.selected_driver_slot == 1U &&
                    again.driver_names[1].empty() &&
                    again.driver_bindings == mcr::app::default_driver_bindings);
        again.screen = FrontendScreen::main_menu;
        static_cast<void>(mcr::app::apply_frontend_action(
            again, FrontendAction::open_single_player));
        ok &= check(again.selected_driver_slot == 1U);
    }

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

    // A synthetic saved championship maps to the garage's list positions and
    // is only erased on request.
    {
        auto bytes = file.bytes();
        constexpr std::size_t record = 0x330U;
        const auto put = [&](std::size_t offset, int value) {
            for (std::size_t i = 0U; i < 4U; ++i)
                bytes[record + offset + i] = static_cast<std::byte>(
                    (static_cast<unsigned>(value) >> (8U * i)) & 0xffU);
        };
        bytes[record + 0x7eU] = std::byte{2};
        bytes[record + 0x7fU] = std::byte{1};
        put(0x84U, 1234);
        for (std::size_t i = 0U; i < 8U; ++i) put(0xa4U + 4U * i, static_cast<int>(i) - 1);
        // model, emblem, armor, special, tires, motor, front ids 4/3/none,
        // back 1, extra Nitro.
        constexpr int car[16]{3, 9, 2, 0, 4, 5, 4, 1, 3, 2, -1, 0, 1, 3, 1, 2};
        for (std::size_t i = 0U; i < 16U; ++i) put(0xc4U + 4U * i, car[i]);
        auto saved = *AsphaltDuellSaveFile::load(bytes);
        FrontendNavigationState loaded;
        mcr::app::load_frontend_profile(saved, loaded);
        const auto& entry = loaded.saved_championships[0];
        ok &= check(entry.present && entry.usable && entry.league == 2U &&
                    entry.credits == 1234 && entry.emblem == 9U &&
                    entry.difficulty ==
                        mcr::app::ChampionshipDifficulty::medium);
        const auto& loadout = entry.loadout;
        ok &= check(loadout.model == 3U && loadout.armor == 2U &&
                    loadout.tires == 4U && loadout.motor == 5U);
        // Weapon id 4 is list cell 0, id 3 is cell 2.
        ok &= check(loadout.front[0].cell == 0U && loadout.front[0].level == 1U &&
                    loadout.front[1].cell == 2U && loadout.front[1].level == 2U &&
                    loadout.front[2].level == 0U);
        ok &= check(loadout.back.cell == 1U && loadout.back.level == 3U &&
                    loadout.special.cell == 0U && loadout.special.level == 1U &&
                    loadout.extra.cell == 3U && loadout.extra.level == 2U);
        ok &= check(mcr::app::championship_car(loadout, entry.emblem) == entry.roster->cars[0]);
        auto promoted = *entry.roster;
        promoted.league = 3;
        promoted.driver_ids[7] = 32;
        promoted.money[7] = 4321;
        promoted.cars[7].motor = 4;
        promoted.order[7] = 6;
        auto campaign = loaded;
        campaign.selected_driver_slot = 0;
        campaign.split_championship = true;
        ok &= check(!mcr::app::stage_championship_promotion(campaign, promoted));
        campaign.split_championship = false;
        auto invalid = promoted;
        invalid.cars[7].model = 8;
        ok &= check(!mcr::app::stage_championship_promotion(campaign, invalid));
        ok &= check(campaign.saved_championships[0].roster == entry.roster);
        ok &= check(mcr::app::stage_championship_promotion(campaign, promoted));
        campaign.championship_credits = 1;
        campaign.loadout.tires = 0;
        auto promoted_file = saved;
        mcr::app::store_frontend_profile(campaign, promoted_file);
        FrontendNavigationState resumed;
        mcr::app::load_frontend_profile(promoted_file, resumed);
        ok &= check(resumed.saved_championships[0].roster == promoted &&
                    !resumed.saved_championships[0].promoted);
        const auto before = saved.bytes();
        mcr::app::store_frontend_profile(loaded, saved);
        auto expected_bytes = before;
        expected_bytes[0xbU] = saved.bytes()[0xbU];
        ok &= check(saved.bytes() == expected_bytes);
        loaded.saved_championships[0] = {};
        loaded.saved_championships[0].erase = true;
        mcr::app::store_frontend_profile(loaded, saved);
        expected_bytes[record + 0x7eU] = std::byte{0};
        ok &= check(saved.bytes() == expected_bytes);
    }

    // Deleting the first of two drivers of one name keeps the other's save.
    {
        auto twins = AsphaltDuellSaveFile::defaults(0U);
        ok &= check(twins.add_driver("Same") && twins.add_driver("Same"));
        auto bytes = twins.bytes();
        bytes[0x330U + 0x2e4U + 0x7eU] = std::byte{4};
        auto two = *AsphaltDuellSaveFile::load(bytes);
        FrontendNavigationState loaded;
        mcr::app::load_frontend_profile(two, loaded);
        loaded.driver_names[1].clear();
        loaded.saved_championships[0] = loaded.saved_championships[1];
        loaded.saved_championships[1] = {};
        mcr::app::store_frontend_profile(loaded, two);
        ok &= check(two.driver_count() == 1U && two.has_championship(0U));
    }

    // Identical human projections can still be different saves. Keep the
    // surviving CPU roster even if deleting a namesake moves its record.
    {
        auto twins = AsphaltDuellSaveFile::defaults(0U);
        ok &= check(twins.add_driver("Same") && twins.add_driver("Same"));
        mcr::formats::AsphaltDuellSavedChampionship roster;
        roster.league = 1;
        roster.next_driver = 23;
        for (int i = 0; i < 8; ++i) {
            roster.driver_ids[i] = i - 1;
            roster.order[i] = 7 - i;
        }
        ok &= check(twins.set_championship(0, roster));
        roster.cars[7].motor = 4;
        ok &= check(twins.set_championship(1, roster));
        FrontendNavigationState loaded;
        mcr::app::load_frontend_profile(twins, loaded);
        ok &= check(loaded.saved_championships[1].roster == roster);
        loaded.driver_names[1].clear();
        loaded.saved_championships[0] = loaded.saved_championships[1];
        loaded.saved_championships[1] = {};
        mcr::app::store_frontend_profile(loaded, twins);
        ok &= check(twins.driver_count() == 1 && twins.championship(0) == roster);
    }

    const auto directory = std::filesystem::temp_directory_path() /
                           "mcr-frontend-profile-test";
    std::filesystem::remove_all(directory);
    const auto path = directory / "AsphaltDuell.ini";
    ok &= check(!mcr::app::read_frontend_profile(path));
    ok &= check(mcr::app::write_frontend_profile(path, file));
    const auto read = mcr::app::read_frontend_profile(path);
    ok &= check(read && read->bytes() == file.bytes());

    // Every experience uses this guard before loading any driver data.
    // Accept ordinary line endings but never a partially parsed version.
    const auto schema = mcr::app::profile_schema_file(path);
    ok &= check(mcr::app::read_profile_schema(path) == 1);
    for (const auto *valid : {"2", "2\n", "2\r\n"}) {
        std::ofstream(schema, std::ios::binary) << valid;
        ok &= check(mcr::app::read_profile_schema(path) == 2);
    }
    for (const auto *invalid : {"", "-1", "0", "1.2", "1\n2", "99999999999999999"}) {
        std::ofstream(schema, std::ios::binary) << invalid;
        ok &= check(mcr::app::read_profile_schema(path) > 2);
    }
    std::filesystem::remove(schema);
    std::filesystem::create_directory(schema);
    ok &= check(mcr::app::read_profile_schema(path) > 2);
    std::filesystem::remove(schema);

    // A previous writer's temporary paths may still be present. A save
    // must leave them alone and atomically replace the destination profile.
    const auto stale = directory / "AsphaltDuell.ini.tmp";
    const auto occupied = directory / "AsphaltDuell.ini.tmp.0";
    std::filesystem::create_directory(stale);
    std::filesystem::create_directory(occupied);
    std::ofstream(stale / "marker") << "old writer";
    std::ofstream(occupied / "marker") << "other writer";
    auto updated = file;
    updated.set_volume(25U);
    const bool saved = mcr::app::write_frontend_profile(path, updated);
    const auto after = mcr::app::read_frontend_profile(path);
    if (!saved || !after || after->bytes() != updated.bytes()) {
        std::cerr << "saving a profile failed when temporary paths were occupied\n";
        ok = false;
    }
    ok &= check(std::filesystem::is_regular_file(stale / "marker"));
    ok &= check(std::filesystem::is_regular_file(occupied / "marker"));
    ok &= check(!std::filesystem::exists(directory / "AsphaltDuell.ini.tmp.1"));

    // A failed final rename leaves the destination and the other writer's
    // staging area intact, and removes our own temporary files.
    const auto blocked = directory / "blocked.ini";
    std::filesystem::create_directory(blocked);
    std::ofstream(blocked / "marker") << "keep";
    ok &= check(!mcr::app::write_frontend_profile(blocked, updated));
    ok &= check(std::filesystem::is_regular_file(blocked / "marker"));
    ok &= check(!std::filesystem::exists(directory / "blocked.ini.tmp.0"));

    const auto malformed = directory / "malformed.ini";
    std::filesystem::copy_file(path, malformed);
    std::filesystem::resize_file(malformed, file.bytes().size() + 1U);
    ok &= check(!mcr::app::read_frontend_profile(malformed));
    std::filesystem::resize_file(malformed, file.bytes().size() - 1U);
    ok &= check(!mcr::app::read_frontend_profile(malformed));
    std::filesystem::remove_all(directory);

    return ok ? 0 : 1;
}

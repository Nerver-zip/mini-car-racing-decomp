#include "mcr/app/enhancements.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/platform/files.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace mcr::app;

FeatureSet mask(unsigned bits) {
    FeatureSet result;
    for (auto &value : result.values) {
        value = (bits & 1U) != 0;
        bits >>= 1;
    }
    return result;
}

// The controller features need the first one. Graphics stand alone.
unsigned possible(unsigned bits) { return bits & 1U ? bits : bits & ~15U; }

// Nothing depends on the last three features. The last two have the opposite
// state of an earlier one here, so that nine bits are enough for all eleven.
unsigned with_last(unsigned bits) { return bits | (~bits & 256U) << 1U | (~bits & 128U) << 3U; }

void matrix() {
    // Exercise imported subsets, including impossible requests (a child
    // without its parent), for both experiences and every installed subset.
    for (const auto mode : {Experience::classic, Experience::enhanced}) {
        for (unsigned chosen = 0; chosen < 512; ++chosen) {
            const unsigned choices = with_last(chosen);
            EnhancementSettings settings;
            settings.experience = mode;
            settings.requested = mask(choices);
            settings.players[3].device_id = "test device";
            settings.players[1].calibration.stick_deadzone = 0.21F;
            const auto file = parse_enhancements(format_enhancements(settings));
            assert(file.problem.empty() && !file.read_only && file.settings == settings);
            for (unsigned present = 0; present < 512; ++present) {
                const unsigned support = with_last(present);
                const auto runtime = resolve_enhancements(file.settings, mask(support));
                const unsigned common = choices & support;
                const bool enhanced = mode == Experience::enhanced;
                const bool enabled = enhanced && (common & 1);
                const auto available = compatible_features(supported_features(), mask(support));
                assert(available == mask(possible(support)));
                assert(compatible_features(mask(choices), available) ==
                       mask(possible(common)));
                assert(runtime.experience == mode);
                assert(runtime.effective == mask(enhanced ? possible(common) : 0));
                assert(runtime.vibration_strength == (enabled && (common & 8) ? 80 : 0));
                if (enabled)
                    assert(runtime.players == settings.players);
                const auto &graphics = runtime.graphics;
                assert(graphics.native == (enhanced && (common & 16)));
                assert(graphics.wide == (enhanced && (common & 32)));
                assert(graphics.art == (enhanced && (common & 64)));
                assert(graphics.filtered == (enhanced && (common & 128)));
                assert(graphics.any() == (enhanced && (common & 0xf0)));
                assert(file.settings == settings);
            }
        }
    }
    EnhancementSettings settings;
    assert(resolve_enhancements(settings).effective == FeatureSet{});
    settings.experience = Experience::enhanced;
    settings.requested[Feature::gamepad] = false;
    assert(resolve_enhancements(settings).effective == mask(0xff0));
    settings.requested[Feature::gamepad] = true;
    const auto frozen = resolve_enhancements(settings);
    settings.requested = {};
    assert(frozen.effective == supported_features());
    assert(resolve_enhancements(settings).effective == FeatureSet{});
}

void configuration(const fs::path &dir) {
    const auto path = dir / "enhancements.json";
    assert(!fs::exists(path) && load_enhancements(dir).settings == EnhancementSettings{});
    assert(parse_enhancements("{}").settings == EnhancementSettings{});
    assert(parse_enhancements(R"({"players":[{}]})").settings == EnhancementSettings{});
    assert(valid_feature_key("future-1") && !valid_feature_key("Future 1"));
    assert(!parse_enhancements("{").problem.empty());
    assert(parse_enhancements(R"({"experience":"other"})").read_only);
    assert(!parse_enhancements(std::string(300000, ' ')).problem.empty());
    assert(!parse_enhancements(std::string(40, '[') + std::string(40, ']')).problem.empty());
    const auto invalid =
        parse_enhancements(R"({"experience":"enhanced","features":{"steering":1,"pedals":true},)"
                           R"("vibration_strength":4294967300,"players":[null]})");
    assert(!invalid.problem.empty() && invalid.settings.experience == Experience::enhanced);
    assert(!invalid.settings.requested[Feature::steering] &&
           invalid.settings.requested[Feature::pedals]);
    assert(invalid.settings.vibration_strength == 0);
    const auto incompatible = R"({"schema":2,"experience":"enhanced"})";
    std::ofstream(path) << incompatible;
    const auto future = load_enhancements(dir);
    assert(future.read_only && !future.problem.empty());
    try {
        save_enhancements(dir, {});
        assert(false);
    } catch (const std::runtime_error &) {
    }
    assert(mcr::platform::read_text(path, 2048) == incompatible);
    std::ofstream(path) << R"({"schema":1,"features":{"gamepad":false,"future":true}})";
    auto edited = load_enhancements(dir).settings;
    assert(!edited.requested[Feature::gamepad] && edited.requested[Feature::pedals]);
    edited.experience = Experience::enhanced;
    edited.players[2].device_id = "USB-3";
    save_enhancements(dir, edited);
    assert(load_enhancements(dir).settings == edited);
    assert(mcr::platform::read_text(path, 128 * 1024)->find("\"future\": true") !=
           std::string::npos);
    for (const auto seats : {"[]", "[{}]", "[{},{},{}]"}) {
        std::ofstream(path) << R"({"players":)" << seats << "}";
        save_enhancements(dir, edited);
        assert(load_enhancements(dir).settings == edited);
    }
    std::ofstream(path) << "broken";
    save_enhancements(dir, edited);
    assert(load_enhancements(dir).settings == edited);
    std::ofstream(path) << "[]";
    save_enhancements(dir, edited);
    assert(load_enhancements(dir).settings == edited);
    assert(mcr::platform::read_text(dir / "enhancements.json.invalid", 10) == "broken");
    assert(mcr::platform::read_text(dir / "enhancements.json.invalid-1", 10) == "[]");
    std::ofstream(path) << R"({"features":[],"players":[{"bindings":{"future_action":[1]},)"
                           R"("calibration":{"future_curve":17}},null]})";
    const auto damaged = load_enhancements(dir);
    assert(!damaged.problem.empty() && damaged.settings.requested == FeatureSet{});
    save_enhancements(dir, edited);
    const auto repaired = *mcr::platform::read_text(path, 128 * 1024);
    assert(repaired.find("future_action") != std::string::npos &&
           repaired.find("future_curve") != std::string::npos);
    assert(load_enhancements(dir).settings == edited);
    const auto newer = R"({"players":[{"version":4294967297}]})";
    std::ofstream(path) << newer;
    assert(load_enhancements(dir).read_only);
    try {
        save_enhancements(dir, edited);
        assert(false);
    } catch (const std::runtime_error &) {
    }
    assert(mcr::platform::read_text(path, 2048) == newer);
    fs::remove(path);
}

void progress(const fs::path &dir) {
    const auto classic = game_profile(dir, Experience::classic);
    const auto enhanced = game_profile(dir, Experience::enhanced);
    assert(game_profile({}, Experience::enhanced).empty());
    assert(classic == dir / "AsphaltDuell.ini" &&
           enhanced == dir / "enhanced" / "AsphaltDuell.ini");
    const auto write = [](const fs::path &profile, std::string_view name, int time, int league) {
        auto file = mcr::formats::AsphaltDuellSaveFile::defaults(0);
        assert(file.add_driver(name) == 0);
        assert(file.record_course_time(4, time, name));
        mcr::formats::AsphaltDuellSavedChampionship campaign;
        campaign.league = league;
        campaign.money[0] = league * 250;
        for (int i = 0; i < 8; ++i) {
            campaign.order[i] = i;
            campaign.driver_ids[i] = i - 1;
        }
        assert(file.set_championship(0, campaign));
        assert(write_frontend_profile(profile, file));
        return file.bytes();
    };
    const auto before = write(classic, "Robin", 1512, 3);
    assert(!read_frontend_profile(enhanced) && !fs::exists(enhanced.parent_path()));
    assert(independent_profiles(classic, enhanced));
    assert(!independent_profiles(classic, classic));
#ifdef _WIN32
    // A custom Classic path cannot create the first Enhanced folder using
    // different casing, even before either file exists.
    assert(!independent_profiles(dir / "ENHANCED" / "asphaltduell.ini", enhanced));
#else
    const auto link = dir / "alias";
    fs::create_directory_symlink(dir, link);
    assert(!independent_profiles(game_profile(link, Experience::enhanced), enhanced));
    assert(independent_profiles(game_profile(link, Experience::classic), enhanced));
    fs::remove(link);
    fs::create_directory_symlink(dir, enhanced.parent_path());
    assert(!independent_profiles(classic, enhanced));
    fs::remove(enhanced.parent_path());
    fs::create_directories(enhanced.parent_path());
    fs::create_hard_link(classic, enhanced);
    assert(!independent_profiles(enhanced, classic));
    fs::remove(enhanced);
    fs::create_directories(dir / "backups");
    fs::create_directory_symlink(dir / "backups", enhanced.parent_path() / "backups");
    assert(!independent_profiles(classic, enhanced));
    fs::remove(enhanced.parent_path() / "backups");
#endif
    const auto second = write(enhanced, "Kim", 1778, 2);
    assert(independent_profiles(classic, enhanced));
    std::ofstream(profile_schema_file(enhanced)) << "2";
    assert(read_profile_schema(classic) == 1 && read_profile_schema(enhanced) == 2);
    for (const auto experience :
         {Experience::enhanced, Experience::classic, Experience::enhanced}) {
        auto preferences = load_enhancements(dir).settings;
        preferences.experience = experience;
        preferences.requested[Feature::gamepad] = false;
        save_enhancements(dir, preferences);
        const auto current = resolve_enhancements(load_enhancements(dir).settings);
        assert(current.experience == experience &&
               current.effective == mask(experience == Experience::enhanced ? 0xff0 : 0));
        const bool first = experience == Experience::classic;
        const auto file = read_frontend_profile(game_profile(dir, current.experience));
        assert(file && file->bytes() == (first ? before : second));
        FrontendNavigationState state;
        load_frontend_profile(*file, state);
        assert(state.driver_names[0] == (first ? "Robin" : "Kim"));
        assert(state.course_record_drivers[4] == state.driver_names[0]);
        assert(state.course_record_ticks[4] == (first ? 1512 : 1778));
        assert(state.saved_championships[0].league == (first ? 3 : 2));
        assert(state.saved_championships[0].credits == (first ? 750 : 500));
    }
}
} // namespace

// MCRE-01 follow-up: Enhanced can share Classic progress on request.
void save_choice(const fs::path &dir) {
    const fs::path user = dir / "save-choice";
    fs::create_directories(user);
    const auto classic = user / "AsphaltDuell.ini";
    const auto separate = user / "enhanced" / "AsphaltDuell.ini";
    // Missing file and older files without the key: separate progress.
    assert(EnhancementSettings{}.progress == EnhancedProgress::separate);
    assert(parse_enhancements(R"({"schema":1,"experience":"enhanced"})").settings.progress ==
           EnhancedProgress::separate);
    const auto shared = parse_enhancements(R"({"experience":"enhanced","progress":"classic"})");
    assert(shared.problem.empty() && shared.settings.progress == EnhancedProgress::classic);
    // An unknown value is neither guessed nor overwritten.
    const auto unknown = parse_enhancements(R"({"experience":"enhanced","progress":"both"})");
    assert(unknown.read_only && unknown.save_choice_unknown && !unknown.problem.empty());
    assert(parse_enhancements(R"({"progress":3})").save_choice_unknown);
    assert(parse_enhancements("{").save_choice_unknown);
    assert(parse_enhancements(R"({"experience":"x"})").save_choice_unknown);
    assert(!parse_enhancements(R"({"features":{"gamepad":3}})").save_choice_unknown);
    std::ofstream(user / "enhancements.json") << R"({"schema":1,"progress":"both"})";
    try {
        save_enhancements(user, {});
        assert(false);
    } catch (const std::runtime_error &) {
    }
    // Round trip, and switching back keeps every other choice.
    EnhancementSettings settings;
    settings.experience = Experience::enhanced;
    settings.progress = EnhancedProgress::classic;
    settings.vibration_strength = 35;
    settings.texture_scale = 4;
    fs::remove(user / "enhancements.json");
    save_enhancements(user, settings);
    assert(load_enhancements(user).settings == settings);
    settings.progress = EnhancedProgress::separate;
    save_enhancements(user, settings);
    assert(load_enhancements(user).settings == settings);
    // The session's save and the save it leaves alone.
    assert(session_profile(user, Experience::classic, EnhancedProgress::classic) == classic);
    assert(session_profile(user, Experience::classic, EnhancedProgress::separate) == classic);
    assert(session_profile(user, Experience::enhanced, EnhancedProgress::separate) == separate);
    assert(session_profile(user, Experience::enhanced, EnhancedProgress::classic) == classic);
    assert(unused_profile(user, Experience::classic, EnhancedProgress::classic) == separate);
    assert(unused_profile(user, Experience::enhanced, EnhancedProgress::separate) == classic);
    assert(unused_profile(user, Experience::enhanced, EnhancedProgress::classic) == separate);
    assert(shares_classic_progress(Experience::enhanced, EnhancedProgress::classic) &&
           !shares_classic_progress(Experience::classic, EnhancedProgress::classic));
    // The capability is advertised with the features but has no switch.
    assert(!find_feature(classic_progress_capability) &&
           valid_feature_key(classic_progress_capability));
}

int main() {
    const auto dir = fs::temp_directory_path() /
                     ("mcr-enhancements-" + std::to_string(mcr::platform::process_id()));
    assert(fs::create_directory(dir));
    matrix();
    configuration(dir);
    progress(dir);
    save_choice(dir);
    fs::remove_all(dir);
}

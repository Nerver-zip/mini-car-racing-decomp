#include "race/options.hpp"

#include "mcr/app/frontend_state.hpp"
#include "mcr/app/race_session.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace mcr::app;

// Compare every field with the invocation made by the menu before it
// became a typed caller. The standalone viewer still accepts this syntax.
void compare(const RaceLaunch &launch) {
    std::vector<std::string> args{"mini-car-racing",
                                  "--dat",
                                  "local media/data.dat",
                                  "--exe",
                                  "local media/AsphaltDuell.exe",
                                  "--font8",
                                  "font.bin",
                                  "--drive",
                                  "--frontend-session",
                                  "--size",
                                  "640",
                                  "480",
                                  launch.fun() ? "--sandbox-course" : "--course",
                                  std::to_string(launch.course),
                                  "--model",
                                  std::to_string(launch.model),
                                  "--variant",
                                  std::to_string(launch.paint),
                                  "--master-volume",
                                  std::to_string(launch.master_volume),
                                  "--car-graphics",
                                  std::to_string(static_cast<unsigned>(launch.car_graphics))};
    if (launch.time_trial()) args.emplace_back("--time-trial");
    if (launch.realistic_car_shadow) args.emplace_back("--realistic-car-shadow");

    std::vector<char *> argv;
    for (auto &arg : args) argv.push_back(arg.data());
    auto parsed = race::parse_options(static_cast<int>(argv.size()), argv.data());
    // Only a typed --exe makes a missing executable an error.
    parsed.executable_explicit = false;
    const auto typed = race::frontend_options(
        launch, {"local media/data.dat", "font.bin", "local media/AsphaltDuell.exe", {}});
    if (parsed != typed) throw std::runtime_error("different viewer options from frontend launch");
}

void reject(const RaceLaunch &launch, const std::string &argument) {
    try {
        (void)race::frontend_options(launch, {});
    } catch (const std::runtime_error &error) {
        if (std::string_view(error.what()).starts_with(argument)) return;
        throw;
    }
    throw std::runtime_error("accepted invalid " + argument);
}

race::Options typed(std::vector<std::string> words) {
    words.insert(words.begin(), {"mcr_race_viewer", "--drive"});
    std::vector<char *> argv;
    for (auto &word : words) argv.push_back(word.data());
    return race::parse_options(static_cast<int>(argv.size()), argv.data());
}

// `reason` is a part of the message, so that a wrong ID is not refused for another reason.
void refuse(const std::vector<std::string> &words, std::string_view reason) {
    std::string line;
    for (const auto &word : words) line += word + ' ';
    try {
        (void)typed(words);
    } catch (const std::runtime_error &error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) return;
        throw std::runtime_error(line + "was refused with: " + error.what());
    }
    throw std::runtime_error("accepted " + line);
}

void arm_the_car_of_the_player() {
    const auto armed = typed({"--versus-cpu", "3", "--model", "7", "--versus-weapons", "7,1",
                              "--versus-rear", "3", "--versus-nitro"});
    if (armed.versus_weapons != std::vector<std::uint8_t>{7U, 1U} || armed.versus_rear != 3U ||
        !armed.versus_nitro)
        throw std::runtime_error("weapons did not reach the options");
    const auto unarmed = typed({"--versus-cpu", "3", "--model", "7"});
    if (!unarmed.versus_weapons.empty() || unarmed.versus_rear || unarmed.versus_nitro)
        throw std::runtime_error("a car has weapons that nobody asked for");
    if (typed({"--versus-weapons", "0,3,4", "--model", "4", "--versus-cpu", "1"})
            .versus_weapons.size() != 3U)
        throw std::runtime_error("model 4 has three places for weapons");

    const std::vector<std::string> race{"--versus-cpu", "3", "--model", "7"};
    const auto with = [&](std::vector<std::string> words) {
        words.insert(words.begin(), race.begin(), race.end());
        return words;
    };
    for (const auto *wrong : {"9", "-1", "", "7,", ",7", "7,,1", "x", "7 1"})
        refuse(with({"--versus-weapons", wrong}), "takes IDs from 0 to 8");
    for (const auto *wrong : {"5", "-1", "", "0,3"})
        refuse(with({"--versus-rear", wrong}), "takes IDs from 0 to 4");
    refuse(with({"--versus-weapons", "3"}), "cannot carry weapon 3");
    refuse(with({"--versus-weapons", "7,1,0"}), "2 places");
    refuse(with({"--versus-rear", "1"}), "cannot carry rear weapon 1");
    refuse({"--versus-weapons", "7", "--model", "7"}, "require --versus-cpu");
    refuse({"--versus-rear", "0", "--model", "7"}, "require --versus-cpu");
    refuse({"--versus-nitro", "--model", "7"}, "require --versus-cpu");
    refuse({"--versus-nitro", "--model", "0", "--versus-cpu", "1"}, "cannot carry Nitro");
}
} // namespace

int main() try {
    RaceLaunch launch;
    compare(launch);
    launch.model = 7;
    launch.paint = 12;
    launch.master_volume = 100;
    launch.car_graphics = CarGraphicsQuality::excellent;
    launch.realistic_car_shadow = true;
    launch.course = 34;
    compare(launch);
    launch.record.versus.emplace();
    compare(launch);
    launch.course = 35;
    reject(launch, "--course");
    launch.record.versus.reset();
    launch.record.fun_session.emplace();
    for (std::size_t course = 41; course <= 51; ++course) {
        launch.course = course;
        compare(launch);
    }
    launch.course = 40;
    reject(launch, "--sandbox-course");
    launch.course = 52;
    reject(launch, "--sandbox-course");
    launch.course = 41;
    launch.model = 8;
    reject(launch, "--model");
    launch.model = 0;
    launch.paint = 13;
    reject(launch, "--variant");
    launch.paint = 1;
    launch.master_volume = 101;
    reject(launch, "--master-volume");
    launch.master_volume = 50;
    // All three settings reach the viewer; only the Time Trial lifts Normal.
    launch.course = 3;
    for (const auto quality : {CarGraphicsQuality::normal, CarGraphicsQuality::good,
                               CarGraphicsQuality::excellent}) {
        const auto level = static_cast<unsigned>(quality);
        launch.car_graphics = quality;
        launch.record.fun_session.reset();
        compare(launch);
        const auto trial = race::frontend_options(launch, {});
        launch.record.versus.emplace();
        compare(launch);
        const auto versus = race::frontend_options(launch, {});
        launch.record.versus.reset();
        if (!trial.time_trial || trial.car_graphics != level || versus.time_trial ||
            versus.car_graphics != level ||
            race::race_sample_grid(trial) != mcr::render::SampleGrid::for_level(level == 0U ? 1U : level) ||
            race::race_sample_grid(versus) != mcr::render::SampleGrid::for_level(level))
            throw std::runtime_error("car graphics did not reach the race view grid");
    }
    launch.car_graphics = static_cast<CarGraphicsQuality>(3);
    reject(launch, "--car-graphics");
    arm_the_car_of_the_player();
    // A value-initialized launch keeps the frontend default.
    if (RaceLaunch{}.car_graphics != CarGraphicsQuality::good)
        throw std::runtime_error("RaceLaunch defaults to a non-Good car graphics level");
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

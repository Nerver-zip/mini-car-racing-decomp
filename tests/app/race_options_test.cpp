#include "race/options.hpp"

#include "mcr/app/frontend_state.hpp"
#include "mcr/app/race_session.hpp"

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
    const auto parsed = race::parse_options(static_cast<int>(argv.size()), argv.data());
    const auto typed = race::frontend_options(launch, "local media/data.dat", "font.bin");
    if (parsed != typed) throw std::runtime_error("different viewer options from frontend launch");
}

void reject(const RaceLaunch &launch, const std::string &argument) {
    try {
        (void)race::frontend_options(launch, {}, {});
    } catch (const std::runtime_error &error) {
        if (std::string_view(error.what()).starts_with(argument)) return;
        throw;
    }
    throw std::runtime_error("accepted invalid " + argument);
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
    launch.car_graphics = static_cast<CarGraphicsQuality>(3);
    reject(launch, "--car-graphics");
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

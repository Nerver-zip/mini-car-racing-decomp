#pragma once

#include "../frontend_navigation_checks.hpp"

#include <iostream>

namespace mcr::app::test {

void check_menu(NavigationChecks &checks);
void check_drivers(NavigationChecks &checks);
void check_multiplayer(NavigationChecks &checks);
void check_selection(NavigationChecks &checks);
void check_championship(NavigationChecks &checks);
void check_races(NavigationChecks &checks);

} // namespace mcr::app::test

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            std::cerr << __FILE__ << ':' << __LINE__ << " CHECK failed: " #condition << '\n';      \
            ++checks.failures;                                                                     \
        }                                                                                          \
    } while (false)

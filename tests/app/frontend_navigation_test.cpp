#include "frontend_navigation_checks.hpp"
#include "navigation/sections.hpp"

#include <cstdlib>
#include <iostream>

int mcr::app::test::run_navigation_checks(NavigationChecks checks) {
    check_menu(checks);
    check_drivers(checks);
    check_multiplayer(checks);
    check_selection(checks);
    check_championship(checks);
    check_races(checks);
    if (checks.failures != 0) {
        std::cerr << checks.failures << " frontend navigation checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "frontend navigation checks passed\n";
    return EXIT_SUCCESS;
}

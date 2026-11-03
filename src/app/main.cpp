#include "mcr/core/version.hpp"

#include <iostream>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Mini Car Racing reconstruction " << mcr::project_version() << '\n';
        return 0;
    }

    std::cout << "Mini Car Racing reconstruction " << mcr::project_version() << '\n'
              << "Research scaffold only. No original game code or assets are bundled.\n"
              << "See docs/ROADMAP.md to begin the first analysis milestone.\n";
    return 0;
}


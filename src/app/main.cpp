#include "mcr/core/version.hpp"

#if MCR_HAS_NATIVE_FRONTEND
#include "mcr/app/native_frontend.hpp"
#endif

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string_view>

namespace {
void print_usage(std::ostream& output, const char* executable) {
    output << "Usage: " << executable
           << " [--frontend] [--dat PATH] [--font8 PATH]\n"
           << "       [--profile PATH | --no-profile] [--version]\n"
           << "The default run plays the English Asphalt Duell intro, then opens\n"
           << "the native frontend. It reads the ignored local DAT and system font.\n"
           << "Drivers, options and records are kept in an AsphaltDuell.ini-compatible\n"
           << "file, by default under $XDG_DATA_HOME/mini-car-racing.\n";
}
std::filesystem::path default_profile_path() {
    if (const char* data = std::getenv("XDG_DATA_HOME"); data && *data)
        return std::filesystem::path{data} / "mini-car-racing" /
               "AsphaltDuell.ini";
    if (const char* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path{home} / ".local" / "share" /
               "mini-car-racing" / "AsphaltDuell.ini";
    return {};
}
}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Mini Car Racing reconstruction " << mcr::project_version() << '\n';
        return 0;
    }
    if (argc == 2 && (std::string_view(argv[1]) == "--help" ||
                      std::string_view(argv[1]) == "-h")) {
        print_usage(std::cout, argv[0]);
        return 0;
    }

    std::filesystem::path dat_path{"extracted/asphalt-duell/datfile.dat"};
    std::filesystem::path font_path{
        "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin"};
    std::filesystem::path profile_path = default_profile_path();
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument(argv[i]);
        if (argument == "--frontend") continue;
        if (argument == "--no-profile") {
            profile_path.clear();
            continue;
        }
        if (argument == "--dat" || argument == "--font8" ||
            argument == "--profile") {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << argument << '\n';
                print_usage(std::cerr, argv[0]);
                return 2;
            }
            const std::filesystem::path value(argv[++i]);
            if (argument == "--dat") dat_path = value;
            else if (argument == "--font8") font_path = value;
            else profile_path = value;
            continue;
        }
        std::cerr << "unknown option: " << argument << '\n';
        print_usage(std::cerr, argv[0]);
        return 2;
    }

#if MCR_HAS_NATIVE_FRONTEND
    try {
        return mcr::app::run_native_frontend(dat_path, font_path,
                                            profile_path);
    } catch (const std::exception& error) {
        std::cerr << "mini-car-racing: " << error.what() << '\n';
        return 1;
    }
#else
    std::cerr << "mini-car-racing was built without the SDL native frontend. "
                 "Configure with MCR_BUILD_VIEWER=ON.\n";
    return 1;
#endif
}


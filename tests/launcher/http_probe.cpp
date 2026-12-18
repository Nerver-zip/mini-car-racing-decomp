// Downloads one file with the launcher's real client, for
// tests/test_launcher_http.py. Usage: URL FILE SIZE SHA256
#include "mcr/launcher/http.hpp"
#include "mcr/platform/files.hpp"

#include <iostream>

int main(int argc, char **argv) {
    if (argc != 5)
        return 2;
    try {
        const auto http = mcr::launcher::make_http_client(true);
        mcr::launcher::ProgressSink progress;
        mcr::launcher::download(
            *http, {argv[1], mcr::platform::from_utf8(argv[2]), std::stoull(argv[3]), argv[4]},
            progress);
        return 0;
    } catch (const mcr::launcher::LauncherError &error) {
        std::cout << error.what() << " | " << error.detail << '\n';
    } catch (const std::exception &error) {
        std::cout << "unexpected: " << error.what() << '\n';
        return 3;
    }
    return 1;
}

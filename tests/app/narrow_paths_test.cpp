// Narrow (char) file names with non-ASCII characters must reach the same
// file through std::filesystem and the C library. On Windows this holds
// only when the process code page is UTF-8, which the executable manifest
// (packaging/windows/utf8.manifest) requests; libstdc++ decodes narrow
// strings as UTF-8, while fopen and argv use the active code page.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {
int failures = 0;
void check(bool ok, const char *what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}
} // namespace

int main() {
#ifdef _WIN32
    check(GetACP() == CP_UTF8, "process code page is UTF-8 (manifest)");
#endif
    namespace fs = std::filesystem;
    // "Jogos ü é" in UTF-8, spelled with escapes so the source stays ASCII.
    const std::string folder = "mcr narrow \xC3\xBC \xC3\xA9";
    std::error_code error;
    const fs::path base = fs::temp_directory_path(error);
    check(!error, "temporary directory");
    const std::string dir = (base / "x").parent_path().string() + "/" + folder;
    fs::path path;
    try {
        path = fs::path(dir);
    } catch (const fs::filesystem_error &) {
        check(false, "narrow UTF-8 string converts to a path");
        return 1;
    }
    fs::remove_all(path, error);
    check(fs::create_directories(path, error) && !error, "create directory");
    {
        std::ofstream out(path / "file.txt", std::ios::binary);
        out << "ok";
        check(out.good(), "write through std::filesystem");
    }
    const std::string narrow_file = dir + "/file.txt";
    if (std::FILE *file = std::fopen(narrow_file.c_str(), "rb")) {
        char buffer[3] = {};
        check(std::fread(buffer, 1, 2, file) == 2 && std::string(buffer) == "ok",
              "read through fopen");
        std::fclose(file);
    } else {
        check(false, "fopen opens the narrow UTF-8 name");
    }
    fs::remove_all(path, error);
    if (failures == 0) std::cout << "narrow_paths_test passed\n";
    return failures == 0 ? 0 : 1;
}

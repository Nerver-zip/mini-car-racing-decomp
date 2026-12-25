// The pictures of the next race are read while a menu is open: all of what was
// asked for last, nothing after a stop, and nothing at all without them.
#include "mcr/app/race_read_ahead.hpp"
#include "mcr/hd/art_file.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
using mcr::app::EnhancedGraphics;
using mcr::app::RaceReadAhead;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

struct Folder {
    fs::path path = fs::temp_directory_path() /
                    ("mcr-read-ahead-" + std::to_string(std::random_device{}()));
    ~Folder() {
        std::error_code error;
        fs::remove_all(path, error);
    }
    void add(std::uint32_t resource, std::uint32_t scale, std::size_t size) const {
        const auto file = mcr::hd::art_file_path(path, {resource, scale, {}, "test-1"});
        fs::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << std::string(size, 'x');
    }
};

RaceReadAhead::Progress wait(const RaceReadAhead &reader) {
    for (int i = 0; i < 2000 && !reader.progress().idle; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    check(reader.progress().idle, "the reader does not finish");
    return reader.progress();
}

void run() {
    const Folder folder;
    constexpr std::size_t large = 3U * 1024U * 1024U + 17U;
    folder.add(0, 2, large);
    folder.add(1, 2, 1000);
    folder.add(357, 4, 500); // only in the other size
    EnhancedGraphics graphics;
    graphics.art = true;
    graphics.cache = folder.path;
    graphics.recipe = "test-1";
    graphics.scale = 2;

    RaceReadAhead reader(graphics);
    check(reader.progress().idle, "nothing to do at first");
    reader.want({0, 357, 99}); // there is no 99
    auto now = wait(reader);
    check(now.files == 2 && now.bytes == large + 500U, "every file that exists, to its end");
    reader.want({0, 357, 99});
    check(reader.progress().idle, "the same race again needs nothing");
    reader.want({1});
    now = wait(reader);
    check(now.files == 1 && now.bytes == 1000U, "another race takes the place of the first");

    // A stop is immediate for the caller, and the same race can follow it.
    reader.want({0});
    reader.stop();
    now = reader.progress();
    check(now.idle && now.files == 0 && now.bytes == 0, "a stop leaves nothing to do");
    reader.want({0});
    now = wait(reader);
    check(now.files == 1 && now.bytes == large, "the race after a stop");

    // Many choices in a row, and the end while one is being read
    for (std::size_t i = 0; i < 200; ++i) reader.want({i % 2U});
    now = wait(reader);
    check(now.files == 1 && now.bytes == 1000U, "only the last choice counts");
    reader.want({0});

    graphics.art = false;
    RaceReadAhead off(graphics);
    off.want({0});
    check(off.progress().idle && off.progress().bytes == 0, "not without the pictures");
}

} // namespace

int main() try {
    run();
    std::cout << "race read-ahead tests passed\n";
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

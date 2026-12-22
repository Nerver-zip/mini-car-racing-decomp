// The tools that make enhanced art: filters, compression, the networks, and
// the library that makes, checks and removes files.
#include "mcr/hd/art_library.hpp"

#include "mcr/platform/files.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace {

namespace fs = std::filesystem;
using namespace mcr;
using hd::Raster;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

// Smooth colours with a little grain and one hard edge, like game art.
Raster sample(int width, int height) {
    Raster result(width, height, 3);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (int c = 0; c < 3; ++c)
                result.at(x, y)[c] = 0.35F + 0.2F * std::sin((static_cast<float>(x) + 0.4F * static_cast<float>(c)) * 0.2F) +
                                     0.1F * std::cos(static_cast<float>(y) * 0.3F) +
                                     (x > width / 2 ? 0.2F : 0.0F) +
                                     static_cast<float>((x * 7 + y * 13) % 5) * 0.01F;
    return result;
}

double difference(const Raster &a, const Raster &b) {
    check(a.width == b.width && a.height == b.height && a.channels == b.channels, "sizes differ");
    double sum = 0;
    for (std::size_t i = 0; i < a.data.size(); ++i)
        sum += static_cast<double>(a.data[i] - b.data[i]) * (a.data[i] - b.data[i]);
    return std::sqrt(sum / static_cast<double>(a.data.size())) * 255;
}

void filters() {
    const auto picture = sample(24, 16);
    using hd::Resample;
    for (const auto method : {Resample::box, Resample::bilinear, Resample::bicubic, Resample::lanczos}) {
        check(difference(hd::resample(picture, 24, 16, method), picture) < 0.01,
              "the same size changes nothing");
        const auto flat = hd::resample(Raster(24, 16, 3, 0.4F), 53, 9, method);
        for (const float v : flat.data) check(std::abs(v - 0.4F) < 1e-4F, "one colour stays");
    }
    const auto flat = hd::blurred(Raster(9, 40, 1, 0.7F), 6);
    for (const float v : flat.data) check(std::abs(v - 0.7F) < 1e-4F, "blurred colour");
    const auto level = [](float r, float g, float b) {
        Raster ground(48, 48, 3);
        for (std::size_t i = 0; i < ground.data.size(); i += 3U)
            ground.data[i] = r, ground.data[i + 1U] = g, ground.data[i + 2U] = b;
        return hd::grown_ground(ground).at(24, 24)[0];
    };
    check(level(0.25F, 0.4F, 0.15F) == 1 && level(0.4F, 0.4F, 0.4F) == 0 && level(0.7F, 0.1F, 0.1F) == 0,
          "grass grows, asphalt and kerbs do not");

    // Coarse snow is noise; a slope of light, faint grain and road lines are not.
    const auto noisy = [](auto &&shade) {
        Raster ground(96, 96, 3);
        std::uint32_t seed = 1;
        for (int y = 0; y < 96; ++y)
            for (int x = 0; x < 96; ++x) {
                seed = seed * 1664525U + 1013904223U;
                const auto grain = static_cast<float>(seed >> 24U) / 255.0F - 0.5F;
                std::fill_n(ground.at(x, y), 3, shade(x, y, grain));
            }
        return hd::noisy_ground(ground).at(48, 48)[0];
    };
    check(noisy([](int, int, float grain) { return 0.7F + 0.4F * grain; }) == 1, "coarse snow");
    check(noisy([](int x, int, float) { return static_cast<float>(x) / 96.0F; }) == 0, "a slope");
    check(noisy([](int, int, float grain) { return 0.3F + 0.05F * grain; }) == 0, "asphalt");
    check(noisy([](int x, int y, float) { return (x + 2 * y) % 24 < 6 ? 0.9F : 0.3F; }) == 0,
          "road lines");
}

void compression() {
    const auto picture = sample(66, 37);
    std::vector<std::byte> blocks;
    hd::compress_bc7(picture, blocks);
    check(blocks.size() == 17U * 10U * 16U, "sides are rounded up");
    const auto lost = difference(hd::decompress_bc7(blocks, 66, 37), picture);
    check(lost < 3.0, "lost too much: " + std::to_string(lost));
    for (const float value : {0.0F, 0.2F, 1.0F}) {
        blocks.clear();
        const Raster flat(4, 4, 3, value);
        hd::compress_bc7(flat, blocks);
        check(difference(hd::decompress_bc7(blocks, 4, 4), flat) < 1.01, "a plain block");
    }
}

void networks() {
    const auto picture = sample(29, 21);
    for (const auto use : {hd::NetworkUse::surfaces, hd::NetworkUse::nature}) {
        const auto &network = hd::network_for(use);
        check(network.channels == 64 && network.scale == 4, "the shape of a network");
        const auto one = hd::run_network(network, picture, hd::Workers(1));
        check(one.width == 116 && one.height == 84, "four times as large");
        // It must stay the same picture. Zeros around it change the edge.
        const auto small = hd::resample(one, 29, 21, hd::Resample::box);
        check(difference(small, picture) < 12.0, "another picture");
        check(hd::run_network(network, picture, hd::Workers(3)).data == one.data,
              "threads change the result");
        std::stop_source stop;
        stop.request_stop();
        check(hd::run_network(network, picture, hd::Workers(2), stop.get_token()).data.empty(),
              "went on after a stop");
    }
    bool refused = false;
    try {
        (void)hd::Network(std::vector<std::byte>(40));
    } catch (const std::runtime_error &) {
        refused = true;
    }
    check(refused, "accepted a file that is no network");
}

void groups() {
    std::set<std::size_t> seen;
    for (const auto &group : hd::art_groups())
        for (const auto entry : hd::art_entries(group.group))
            check(seen.insert(entry).second, "an entry in two groups");
    for (const auto &range : hd::art_ranges())
        for (std::size_t i = range.first; i <= range.last; ++i) {
            const bool made = hd::is_picture(range.kind) && range.kind != hd::ArtClass::route &&
                              range.kind != hd::ArtClass::movie;
            check(seen.contains(i) == made, "entry " + std::to_string(i) + " has the wrong group");
        }
    check(seen.contains(hd::program_art), "the program's art is forgotten");
}

void library(const fs::path &cache) {
    // A button: 112x23 pixels without a header.
    std::vector<std::byte> source(112U * 23U * 3U, std::byte{90});
    const auto read = [&](std::size_t) { return source; };
    const hd::ArtLibrary art(cache, 2, read, std::nullopt);
    using State = hd::ArtLibrary::State;
    int runs = 0;
    const hd::ArtMaker maker(
        [&](hd::NetworkUse, const Raster &rgb) {
            ++runs;
            return hd::resample(rgb, rgb.width * 4, rgb.height * 4, hd::Resample::bicubic);
        },
        2);
    std::uint64_t pixels = 0;
    const auto count = [&](std::uint64_t more) { pixels += more; };
    check(art.state(111) == State::missing && art.bytes(111) == 0, "nothing was made yet");
    art.make(111, maker, 2, count);
    const auto work = art.work(111);
    check(art.state(111) == State::current && runs == 1 && work.pictures == 1 &&
              pixels == work.pixels && art.bytes(111) > 224U * 46U * 4U,
          "a finished entry");
    hd::ArtFile file(cache / hd::art_recipe / "2x" / "111.art");
    const auto picture = file.read(0);
    check(picture.width == 224 && picture.height == 46 && picture.bytes[0] == std::byte{90},
          "twice as large and the same colour");

    source[5] = std::byte{91};
    check(art.state(111) == State::outdated, "noticed other game files");
    source[5] = std::byte{90};
    check(hd::ArtLibrary(cache, 4, read, std::nullopt).state(111) == State::missing, "another scale");

    // A stop leaves the finished entries and nothing else.
    const hd::ArtMaker stopped([](hd::NetworkUse, const Raster &) { return Raster{}; }, 2);
    bool cancelled = false;
    try {
        art.make(112, stopped, 2, count);
    } catch (const hd::Cancelled &) {
        cancelled = true;
    }
    check(cancelled && art.state(112) == State::missing && art.state(111) == State::current,
          "a stop in the middle");
    fs::create_directories(cache / "older-recipe" / "2x");
    std::ofstream(cache / "older-recipe" / "2x" / "111.art") << "old";
    std::ofstream(cache / "lock") << "";
    art.clean();
    check(!fs::exists(cache / "older-recipe") && fs::exists(cache / "lock") &&
              art.state(111) == State::current,
          "cleaning keeps current art only");
    std::ofstream(cache / hd::art_recipe / "2x" / "112.art.part") << "cut off";
    check(hd::ArtLibrary::remove(cache, hd::ArtGroup::cars) == 0U &&
              art.state(111) == State::current,
          "removed another group");
    check(hd::ArtLibrary::remove(cache, hd::ArtGroup::menus) > 0U && art.state(111) == State::missing,
          "did not remove the group");
    check(!fs::exists(cache / hd::art_recipe / "2x" / "112.art.part"), "left an unfinished file");
}

} // namespace

int main() {
    const auto dir = fs::temp_directory_path() /
                     ("mcr-art-maker-" + std::to_string(platform::process_id()));
    int result = 0;
    try {
        filters();
        compression();
        networks();
        groups();
        library(dir);
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        result = 1;
    }
    fs::remove_all(dir);
    return result;
}

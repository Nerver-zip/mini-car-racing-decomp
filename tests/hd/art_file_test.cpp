// Generated art must be read back exactly, and a damaged, cut off or foreign
// file must be refused with a reason.
#include "mcr/hd/art_file.hpp"
#include "mcr/hd/art_maker.hpp"
#include "mcr/hd/jpeg.hpp"

#include "mcr/platform/files.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {

namespace fs = std::filesystem;
using namespace mcr;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

template <class Action> bool refused(const Action &action) {
    try {
        action();
    } catch (const std::runtime_error &error) {
        check(!std::string(error.what()).empty(), "a problem without a reason");
        return true;
    }
    return false;
}

std::vector<std::byte> noise(std::size_t size, unsigned seed) {
    std::vector<std::byte> result(size);
    for (auto &byte : result) {
        seed = seed * 1103515245U + 12345U;
        byte = static_cast<std::byte>(seed >> 16U);
    }
    return result;
}

std::string load(const fs::path &path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

void store(const fs::path &path, const std::string &text) {
    std::ofstream(path, std::ios::binary) << text;
}

void sizes() {
    using hd::PixelFormat;
    check(hd::art_picture_size(PixelFormat::rgba8, 3, 5, 1) == 60U, "RGBA size");
    // 8x8, 4x4, 2x2 and 1x1 need 4, 1, 1 and 1 blocks.
    check(hd::art_picture_size(PixelFormat::bc7, 8, 8, 4) == 7U * 16U, "BC7 size with levels");
    check(!hd::art_picture_size(PixelFormat::rgba8, 0, 5, 1), "a picture without pixels");
    check(!hd::art_picture_size(PixelFormat::rgba8, 4, 4, 9), "more levels than pixels");
    check(!hd::art_picture_size(PixelFormat::rgba8, 0xffffffffU, 0xffffffffU, 1), "overflow");
    check(!hd::art_picture_size(static_cast<PixelFormat>(99), 4, 4, 1), "unknown format");
    const std::string text = "123456789";
    check(hd::crc32(std::as_bytes(std::span(text))) == 0xcbf43926U, "CRC-32");
}

void files(const fs::path &dir) {
    hd::ArtStamp stamp{261, 2, {}, "mix-1"};
    stamp.source[5] = std::byte{7};
    const std::vector<hd::ArtPicture> pictures{
        {hd::PixelFormat::rgba8, 5, 3, 1, noise(60, 1)},
        {hd::PixelFormat::bc7, 8, 8, 4, noise(112, 2)},
    };
    const auto path = hd::art_file_path(dir, stamp);
    check(path == dir / "mix-1" / "2x" / "261.art", "the place of a file");
    hd::write_art_file(path, stamp, pictures);
    check(std::distance(fs::directory_iterator(path.parent_path()), {}) == 1,
          "left something beside the file");
    {
        hd::ArtFile file(path);
        check(file.stamp() == stamp && file.entries().size() == 2U, "the stamp changed");
        for (const std::size_t i : {1U, 0U}) {
            const auto picture = file.read(i);
            check(picture.format == pictures[i].format && picture.width == pictures[i].width &&
                      picture.height == pictures[i].height &&
                      picture.levels == pictures[i].levels && picture.bytes == pictures[i].bytes,
                  "a picture changed");
        }
    }
    const auto good = load(path);
    for (std::size_t size = 0; size < good.size(); ++size) {
        store(path, good.substr(0, size));
        check(refused([&] { hd::ArtFile file(path); }), "accepted a cut off file");
    }
    // Any changed byte is noticed when its picture is read, or as a stamp
    // that no longer matches.
    for (std::size_t at = 0; at < good.size(); ++at) {
        auto bad = good;
        bad[at] = static_cast<char>(bad[at] ^ 0x55);
        store(path, bad);
        bool noticed = refused([&] {
            hd::ArtFile file(path);
            if (!(file.stamp() == stamp)) throw std::runtime_error("another stamp");
            for (std::size_t i = 0; i < file.entries().size(); ++i) (void)file.read(i);
        });
        check(noticed, "missed a changed byte at " + std::to_string(at));
    }
    fs::remove(path);
    check(refused([&] { hd::ArtFile file(path); }), "opened a missing file");
}

// The project's own pictures come as JPEG and become a texture when they are shown.
void downloaded(const fs::path &dir) {
    hd::Rgb8Image image{40, 24, {}};
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x)
            for (const int value : {40 + x * 4, 60 + y * 6, 128})
                image.rgb.push_back(static_cast<std::uint8_t>(value));
    const auto bytes = hd::write_jpeg(image, 95);
    const auto near = [](int a, int b) { return std::abs(a - b) <= 8; };
    const auto back = hd::read_jpeg(bytes, 40, 24);
    for (std::size_t i = 0; i < image.rgb.size(); ++i)
        check(near(back.rgb.at(i), image.rgb[i]), "JPEG shows another colour");
    check(refused([&] { (void)hd::read_jpeg(bytes, 24, 40); }), "a JPEG picture of another size");
    check(refused([&] { (void)hd::read_jpeg(std::span(bytes).first(20), 40, 24); }),
          "a cut off JPEG picture");
    check(refused([&] { (void)hd::read_jpeg(noise(500, 3), 40, 24); }), "noise as JPEG");

    const hd::ArtStamp stamp{1001, 2, {}, "studio-1"};
    const auto path = dir / "track.art";
    const hd::ArtPicture stored{hd::PixelFormat::jpeg, 40, 24, 3, bytes};
    hd::write_art_file(path, stamp, std::span(&stored, 1));
    const auto texture = hd::as_texture(hd::ArtFile(path).read(0));
    check(texture.format == hd::PixelFormat::bc7 && texture.levels == 3 &&
              hd::art_picture_size(texture.format, 40, 24, 3) == texture.bytes.size(),
          "the texture has every level");
    const auto blocks = std::span(texture.bytes).first(10U * 6U * 16U);
    const auto shown = hd::decompress_bc7(blocks, 40, 24);
    for (std::size_t i = 0; i < image.rgb.size(); ++i)
        check(near(static_cast<int>(shown.data[i] * 255), image.rgb[i]), "the texture's colour");
    // A size that no texture can have is refused before anything is unpacked.
    auto wrong = stored;
    wrong.width = 100000;
    bool bad = false;
    try {
        hd::write_art_file(path, stamp, std::span(&wrong, 1));
    } catch (const std::invalid_argument &) {
        bad = true;
    }
    check(bad, "an impossible JPEG picture");
}

// An interrupted run is continued after its last good picture.
void continued(const fs::path &dir) {
    const hd::ArtStamp stamp{7, 2, {}, "mix-1"};
    std::vector<hd::ArtPicture> pictures;
    for (unsigned i = 0; i < 4U; ++i)
        pictures.push_back({hd::PixelFormat::rgba8, 5, 3 + i, 1, noise(20U * (3U + i), i)});
    const auto path = hd::art_file_path(dir, stamp);
    auto unfinished = path;
    unfinished += hd::unfinished_art;
    { hd::ArtWriter nothing(path, stamp, 4); }
    check(!fs::exists(unfinished), "a run without pictures left a file");
    const auto begin = [&](std::size_t count) {
        fs::remove(unfinished);
        hd::ArtWriter file(path, stamp, 4);
        for (std::size_t i = 0; i < count; ++i) file.add(pictures[i]);
    };
    const auto end = [&](std::size_t kept, const std::string &what) {
        check(!fs::exists(path), what + ": looks finished");
        {
            hd::ArtWriter file(path, stamp, 4);
            check(file.kept() == kept, what + ": kept " + std::to_string(file.kept()));
            for (std::size_t i = kept; i < 4U; ++i) file.add(pictures[i]);
            file.finish();
        }
        {
            hd::ArtFile file(path); // Windows does not delete an open file
            for (std::size_t i = 0; i < 4U; ++i)
                check(file.read(i).bytes == pictures[i].bytes, what + ": another picture");
        }
        check(!fs::exists(unfinished), what + ": left something");
        fs::remove(path);
    };
    for (const std::size_t count : {1U, 3U, 4U}) {
        begin(count);
        check(hd::ArtWriter::kept(path, stamp) == count, "what is left is known");
        end(count, "went on after " + std::to_string(count));
    }
    begin(3);
    auto text = load(unfinished);
    text[text.size() - 5U] ^= 1; // in the third picture
    store(unfinished, text);
    end(2, "a damaged picture");
    begin(3);
    store(unfinished, load(unfinished).substr(0, 30));
    end(0, "a damaged start");
    begin(3);
    auto other = stamp;
    other.source[1] = std::byte{1};
    check(hd::ArtWriter::kept(path, other) == 0U, "pictures of other game files");
    {
        hd::ArtWriter file(path, other, 4);
        check(file.kept() == 0U, "went on with pictures of other game files");
    }
    end(0, "started again");
}

} // namespace

int main() {
    const auto dir = fs::temp_directory_path() /
                     ("mcr-art-file-" + std::to_string(platform::process_id()));
    int result = 0;
    try {
        fs::create_directory(dir);
        sizes();
        files(dir);
        continued(dir);
        downloaded(dir);
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        result = 1;
    }
    fs::remove_all(dir);
    return result;
}

// Asset-free checks of package data discovery and the bounded GDATA lookup.
// A synthetic PE32 stands in for AsphaltDuell.exe; no game data is used.
#include "mcr/app/game_data.hpp"
#include "mcr/app/installation.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<std::byte>;

int failures = 0;
void check(bool ok, const char *what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

void put16(Bytes &b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 2)
        b.resize(at + 2);
    b[at] = std::byte(v & 0xFF);
    b[at + 1] = std::byte((v >> 8) & 0xFF);
}
void put32(Bytes &b, std::size_t at, std::uint32_t v) {
    put16(b, at, v & 0xFFFF);
    put16(b, at + 2, v >> 16);
}

// A blob decode_system_font accepts: header, 256 empty glyph records.
Bytes font_blob(std::uint32_t line_height) {
    Bytes b(20 + 256 * 20 + 4);
    put32(b, 0, 20);
    put32(b, 4, line_height);
    put32(b, 8, 12);
    put32(b, 12, 11);
    put32(b, 16, 4);
    return b;
}

// Minimal PE32 with one .rsrc section holding GDATA/<names>/1031.
Bytes pe_with(const std::vector<std::pair<std::u16string, Bytes>> &resources) {
    constexpr std::uint32_t section_rva = 0x1000, raw = 0x200;
    Bytes tree;
    const auto name_count = static_cast<std::uint32_t>(resources.size());
    // Layout: root dir(1 entry) | type dir(n) | n language dirs(1) | n data
    // entries | strings | blobs.
    const std::uint32_t root = 0, type = 16 + 8, langs = type + 16 + 8 * name_count;
    const std::uint32_t data = langs + name_count * (16 + 8);
    std::uint32_t strings = data + name_count * 16;
    std::vector<std::uint32_t> name_at;
    const std::u16string gdata = u"GDATA";
    std::uint32_t cursor = strings;
    const auto string_at = [&](const std::u16string &s) {
        const auto at = cursor;
        put16(tree, at, static_cast<std::uint32_t>(s.size()));
        for (std::size_t i = 0; i < s.size(); ++i)
            put16(tree, at + 2 + static_cast<std::uint32_t>(i) * 2, s[i]);
        cursor += 2 + static_cast<std::uint32_t>(s.size()) * 2;
        cursor = (cursor + 3U) & ~3U;
        return at;
    };
    const auto gdata_at = string_at(gdata);
    for (const auto &r : resources)
        name_at.push_back(string_at(r.first));
    std::vector<std::uint32_t> blob_at;
    for (const auto &r : resources) {
        blob_at.push_back(cursor);
        if (tree.size() < cursor + r.second.size())
            tree.resize(cursor + r.second.size());
        std::copy(r.second.begin(), r.second.end(), tree.begin() + cursor);
        cursor += static_cast<std::uint32_t>(r.second.size());
        cursor = (cursor + 3U) & ~3U;
    }
    tree.resize(cursor);
    put16(tree, root + 12, 1);
    put32(tree, root + 16, 0x80000000U | gdata_at);
    put32(tree, root + 20, 0x80000000U | type);
    put16(tree, type + 12, name_count);
    for (std::uint32_t i = 0; i < name_count; ++i) {
        const auto lang = langs + i * 24;
        put32(tree, type + 16 + i * 8, 0x80000000U | name_at[i]);
        put32(tree, type + 20 + i * 8, 0x80000000U | lang);
        put16(tree, lang + 14, 1);
        put32(tree, lang + 16, 1031);
        put32(tree, lang + 20, data + i * 16);
        put32(tree, data + i * 16, section_rva + blob_at[i]);
        put32(tree, data + i * 16 + 4, static_cast<std::uint32_t>(resources[i].second.size()));
    }

    Bytes image(raw);
    put16(image, 0, 0x5A4D);
    put32(image, 0x3C, 0x80);
    put32(image, 0x80, 0x00004550);
    put16(image, 0x80 + 6, 1);           // sections
    put16(image, 0x80 + 20, 0xE0);       // optional header size
    const std::size_t optional = 0x80 + 24;
    put16(image, optional, 0x10B);
    put32(image, optional + 96 + 16, section_rva);
    put32(image, optional + 96 + 20, static_cast<std::uint32_t>(tree.size()));
    const std::size_t section = optional + 0xE0;
    put32(image, section + 8, static_cast<std::uint32_t>(tree.size()));
    put32(image, section + 12, section_rva);
    put32(image, section + 16, static_cast<std::uint32_t>(tree.size()));
    put32(image, section + 20, raw);
    image.resize(raw);
    image.insert(image.end(), tree.begin(), tree.end());
    return image;
}

void write(const fs::path &path, const Bytes &bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

void extraction() {
    const auto big = font_blob(14), small = font_blob(9);
    const auto image = pe_with({{u"CGSYSTEMFONT6", small}, {u"CGSYSTEMFONT8", big}});
    const auto eight = mcr::app::extract_gdata_resource(image, "CGSYSTEMFONT8");
    check(eight && *eight == big, "extracts CGSYSTEMFONT8");
    const auto six = mcr::app::extract_gdata_resource(image, "cgsystemfont6");
    check(six && *six == small, "names match case-insensitively");
    check(!mcr::app::extract_gdata_resource(image, "CGSYSTEMFONT7"), "absent name");
    for (std::size_t cut : {std::size_t{0}, std::size_t{0x40}, std::size_t{0x150},
                            image.size() - 8}) {
        const Bytes truncated(image.begin(), image.begin() + static_cast<std::ptrdiff_t>(cut));
        check(!mcr::app::extract_gdata_resource(truncated, "CGSYSTEMFONT8"), "truncated image");
    }
    auto pe32plus = image;
    put16(pe32plus, 0x80 + 24, 0x20B);
    check(!mcr::app::extract_gdata_resource(pe32plus, "CGSYSTEMFONT8"), "rejects PE32+");
}

void resolution(const fs::path &root) {
    // A space and non-ASCII characters in the per-user path (UTF-8 source).
    const auto pkg = root / "pkg", user = root / fs::path(u8"user \u00e9t\u00e9 \u65e5\u672c");
    const Bytes dat(64, std::byte{1});
    mcr::app::GameDataRequest request;
    request.executable_dir = pkg;
    request.user_dir = user;
    try {
        (void)mcr::app::resolve_game_data(request);
        check(false, "missing data throws");
    } catch (const mcr::app::GameDataMissing &e) {
        check(std::string(e.what()).find("datfile.dat") != std::string::npos,
              "message names the DAT");
    }

    // An upper-case CD copy with only the executable for fonts.
    write(pkg / "data" / "DATFILE.DAT", dat);
    const auto big = font_blob(14), small = font_blob(9);
    write(pkg / "data" / "ASPHALTDUELL.EXE",
          pe_with({{u"CGSYSTEMFONT6", small}, {u"CGSYSTEMFONT8", big}}));
    const auto found = mcr::app::resolve_game_data(request);
    check(found.fonts_extracted, "fonts come from the executable");
    check(fs::equivalent(found.dat, pkg / "data" / "DATFILE.DAT"), "case-insensitive DAT");
    check(found.font8 == request.user_dir / "cache" / "GDATA_CGSYSTEMFONT8.bin", "font cache");
    check(fs::file_size(found.font8) == big.size(), "cached FONT8 bytes");
    check(fs::exists(request.user_dir / "cache" / "GDATA_CGSYSTEMFONT6.bin"), "cached FONT6");

    // Extracted resources take precedence over the executable.
    write(pkg / "data" / "resources" / "GDATA_CGSYSTEMFONT8.bin", big);
    const auto direct = mcr::app::resolve_game_data(request);
    check(!direct.fonts_extracted && direct.font8.parent_path().filename() == "resources",
          "extracted fonts preferred");

    // --data wins and is the only directory searched.
    auto explicit_request = request;
    explicit_request.data_dir = root / "elsewhere";
    try {
        (void)mcr::app::resolve_game_data(explicit_request);
        check(false, "--data without files throws");
    } catch (const mcr::app::GameDataMissing &e) {
        check(std::string(e.what()).find("package") == std::string::npos,
              "--data searches nothing else");
    }

    // Explicit --dat and --font8 need no directory at all.
    mcr::app::GameDataRequest files;
    files.dat = pkg / "data" / "DATFILE.DAT";
    files.font8 = pkg / "data" / "resources" / "GDATA_CGSYSTEMFONT8.bin";
    check(mcr::app::resolve_game_data(files).dat == *files.dat, "explicit files");
    // A build with another hash still supplies fonts, never its offsets.
    check(found.executable.empty(), "an unknown executable is left out");
    files.executable = pkg / "data" / "ASPHALTDUELL.EXE";
    try {
        (void)mcr::app::resolve_game_data(files);
        check(false, "--exe must be the supported build");
    } catch (const mcr::app::GameDataMissing &) {
    }
}

// An installed game accepts only its own base, whatever else is around.
void installed(const fs::path &root) {
    const auto base = root / "Mini Car Racing";
    const auto program = base / "game" / "0.2.0";
    fs::create_directories(program);
    check(!mcr::app::managed_installation(program), "no record, no installation");
    write(base / "installation.json", Bytes(2));
    const auto paths = mcr::app::managed_installation(program);
    check(paths && paths->root == base, "found from the game folder");
    check(mcr::app::managed_installation(base / "launcher" / "0.1.0").has_value(), "and launcher");
    check(!mcr::app::managed_installation(base), "a program in the root is not a version");

    mcr::app::GameDataRequest request;
    request.executable_dir = program;
    request.user_dir = root / "user";
    request.working_dir = root;
    request.environment_dir = root / "media";
    request.installed_dir = paths->original();
    const auto image = pe_with({{u"CGSYSTEMFONT6", font_blob(9)}, {u"CGSYSTEMFONT8", font_blob(14)}});
    for (const auto &usable : {root / "media", program / "data", root / "extracted/asphalt-duell"}) {
        write(usable / "datfile.dat", Bytes(64));
        write(usable / "AsphaltDuell.exe", image);
    }
    const auto problem = [&] {
        try {
            (void)mcr::app::resolve_game_data(request);
        } catch (const mcr::app::GameDataMissing &e) {
            return std::string(e.what());
        }
        return std::string();
    };
    check(problem().find("datfile.dat is missing") != std::string::npos &&
              problem().find("Repair") != std::string::npos,
          "no fallback to other data");
    write(paths->original() / "datfile.dat", Bytes(64));
    check(problem().find("missing or incomplete") != std::string::npos, "a short DAT is refused");
    fs::resize_file(paths->original() / "datfile.dat", mcr::app::original_dat.size); // sparse
    check(problem().find("AsphaltDuell.exe is missing") != std::string::npos, "both are needed");
    write(paths->original() / "AsphaltDuell.exe", image);
    check(problem().find("AsphaltDuell.exe is damaged") != std::string::npos, "hash checked");
    // An explicit choice still works for advanced use.
    request.data_dir = root / "media";
    check(mcr::app::resolve_game_data(request).origin == root / "media", "--data overrides");
}

} // namespace

int main() {
    extraction();
    const auto root = fs::temp_directory_path() /
                      ("mcr-game-data-test-" + std::to_string(std::rand() % 100000));
    std::error_code ignored;
    fs::remove_all(root, ignored);
    try {
        resolution(root);
        installed(root / "installed");
    } catch (const std::exception &e) {
        std::cerr << "FAIL: unexpected exception: " << e.what() << '\n';
        ++failures;
    }
    fs::remove_all(root, ignored);
    if (failures)
        return 1;
    std::cout << "game-data: ok\n";
    return 0;
}

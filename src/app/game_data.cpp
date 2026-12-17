#include "mcr/app/game_data.hpp"

#include "mcr/formats/asphalt_duell_system_font.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#endif

namespace mcr::app {
namespace fs = std::filesystem;

namespace {

constexpr std::size_t max_executable_size = 16U * 1024U * 1024U;
constexpr std::size_t max_font_size = 64U * 1024U;

struct Reader {
    std::span<const std::byte> bytes;
    [[nodiscard]] bool has(std::size_t offset, std::size_t size) const noexcept {
        return offset <= bytes.size() && size <= bytes.size() - offset;
    }
    [[nodiscard]] std::uint32_t u16(std::size_t offset) const noexcept {
        return std::to_integer<std::uint32_t>(bytes[offset]) |
               std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U;
    }
    [[nodiscard]] std::uint32_t u32(std::size_t offset) const noexcept {
        return u16(offset) | u16(offset + 2) << 16U;
    }
};

struct Section {
    std::uint32_t virtual_address, virtual_size, raw_offset, raw_size;
};

std::optional<std::size_t> file_offset(const std::vector<Section> &sections, std::uint32_t rva,
                                       std::uint32_t size, std::size_t image_size) {
    for (const auto &s : sections) {
        const auto extent = std::max(s.virtual_size, s.raw_size);
        if (s.virtual_address <= rva &&
            std::uint64_t{rva} + size <= std::uint64_t{s.virtual_address} + extent) {
            const auto delta = rva - s.virtual_address;
            if (std::uint64_t{delta} + size > s.raw_size ||
                std::uint64_t{s.raw_offset} + delta + size > image_size)
                return std::nullopt;
            return std::size_t{s.raw_offset} + delta;
        }
    }
    return std::nullopt;
}

bool same_name(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

// File names on a copied CD may be upper case on a case-sensitive system.
std::optional<fs::path> find_file(const fs::path &directory, std::string_view name) {
    std::error_code error;
    const auto exact = directory / fs::path(std::u8string(name.begin(), name.end()));
    if (fs::is_regular_file(exact, error))
        return exact;
    if (!fs::is_directory(directory, error))
        return std::nullopt;
    for (fs::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        const auto file = it->path().filename().u8string();
        if (same_name({reinterpret_cast<const char *>(file.data()), file.size()}, name) &&
            it->is_regular_file(error))
            return it->path();
    }
    return std::nullopt;
}

std::optional<std::vector<std::byte>> read_bounded(const fs::path &path, std::size_t limit) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        return std::nullopt;
    const auto end = file.tellg();
    if (end < 0 || static_cast<std::uint64_t>(end) > limit)
        return std::nullopt;
    std::vector<std::byte> bytes(static_cast<std::size_t>(end));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file)
        return std::nullopt;
    return bytes;
}

bool valid_font(std::span<const std::byte> bytes) {
    return formats::decode_system_font(bytes).has_value();
}

std::string display(const fs::path &path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char *>(text.data()), text.size()};
}

struct Candidate {
    fs::path directory;
    std::string label;
};

}  // namespace

std::optional<std::vector<std::byte>> extract_gdata_resource(std::span<const std::byte> image,
                                                             std::string_view name) {
    const Reader r{image};
    if (!r.has(0, 0x40) || r.u16(0) != 0x5A4DU)
        return std::nullopt;
    const std::size_t pe = r.u32(0x3C);
    if (!r.has(pe, 24) || r.u32(pe) != 0x00004550U)
        return std::nullopt;
    const auto section_count = r.u16(pe + 6);
    const auto optional_size = r.u16(pe + 20);
    const auto optional = pe + 24;
    if (!r.has(optional, 96 + 3 * 8) || r.u16(optional) != 0x10BU)
        return std::nullopt;
    const auto resource_rva = r.u32(optional + 96 + 2 * 8);
    const auto resource_size = r.u32(optional + 96 + 2 * 8 + 4);
    std::vector<Section> sections;
    const auto table = optional + optional_size;
    for (std::uint32_t i = 0; i < section_count; ++i) {
        const auto at = table + i * 40U;
        if (!r.has(at, 40))
            return std::nullopt;
        sections.push_back({r.u32(at + 12), r.u32(at + 8), r.u32(at + 20), r.u32(at + 16)});
    }
    const auto base = file_offset(sections, resource_rva, resource_size, image.size());
    if (!base)
        return std::nullopt;
    const Reader tree{image.subspan(*base, resource_size)};

    const auto entry_name = [&](std::uint32_t word) -> std::optional<std::string> {
        if (!(word & 0x80000000U))
            return std::nullopt;
        const std::size_t at = word & 0x7FFFFFFFU;
        if (!tree.has(at, 2))
            return std::nullopt;
        const auto length = tree.u16(at);
        if (!tree.has(at + 2, std::size_t{length} * 2))
            return std::nullopt;
        std::string text;
        for (std::uint32_t i = 0; i < length; ++i) {
            const auto unit = tree.u16(at + 2 + i * 2);
            if (unit > 0x7F)
                return std::nullopt;
            text.push_back(static_cast<char>(unit));
        }
        return text;
    };
    struct Entry {
        std::uint32_t name, child;
    };
    const auto entries = [&](std::size_t directory) -> std::optional<std::vector<Entry>> {
        if (!tree.has(directory, 16))
            return std::nullopt;
        const auto count = tree.u16(directory + 12) + tree.u16(directory + 14);
        if (!tree.has(directory + 16, std::size_t{count} * 8))
            return std::nullopt;
        std::vector<Entry> result;
        for (std::uint32_t i = 0; i < count; ++i)
            result.push_back(
                {tree.u32(directory + 16 + i * 8), tree.u32(directory + 20 + i * 8)});
        return result;
    };
    const auto subdirectory = [&](std::size_t parent,
                                  std::string_view wanted) -> std::optional<std::size_t> {
        const auto list = entries(parent);
        if (!list)
            return std::nullopt;
        for (const auto &e : *list) {
            const auto text = entry_name(e.name);
            if (text && same_name(*text, wanted) && (e.child & 0x80000000U))
                return e.child & 0x7FFFFFFFU;
        }
        return std::nullopt;
    };

    const auto type = subdirectory(0, "GDATA");
    const auto named = type ? subdirectory(*type, name) : std::nullopt;
    const auto languages = named ? entries(*named) : std::nullopt;
    if (!languages || languages->empty())
        return std::nullopt;
    // The pinned build stores the fonts under German (1031); accept the
    // first data leaf otherwise.
    auto leaf = std::find_if(languages->begin(), languages->end(), [](const Entry &e) {
        return e.name == 1031U && !(e.child & 0x80000000U);
    });
    if (leaf == languages->end())
        leaf = std::find_if(languages->begin(), languages->end(),
                            [](const Entry &e) { return !(e.child & 0x80000000U); });
    if (leaf == languages->end() || !tree.has(leaf->child, 8))
        return std::nullopt;
    const auto data_rva = tree.u32(leaf->child);
    const auto data_size = tree.u32(leaf->child + 4);
    if (data_size == 0 || data_size > max_font_size)
        return std::nullopt;
    const auto at = file_offset(sections, data_rva, data_size, image.size());
    if (!at)
        return std::nullopt;
    const auto blob = image.subspan(*at, data_size);
    return std::vector<std::byte>(blob.begin(), blob.end());
}

fs::path user_data_directory() {
#ifdef _WIN32
    if (const wchar_t *appdata = _wgetenv(L"APPDATA"); appdata && *appdata)
        return fs::path(appdata) / "mini-car-racing";
    if (const wchar_t *profile = _wgetenv(L"USERPROFILE"); profile && *profile)
        return fs::path(profile) / "AppData" / "Roaming" / "mini-car-racing";
    return {};
#else
    if (const char *data = std::getenv("XDG_DATA_HOME"); data && *data)
        return fs::path(data) / "mini-car-racing";
    if (const char *home = std::getenv("HOME"); home && *home)
        return fs::path(home) / ".local" / "share" / "mini-car-racing";
    return {};
#endif
}

fs::path executable_directory() {
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const auto n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (n == 0)
            return {};
        if (n < buffer.size()) {
            buffer.resize(n);
            return fs::path(buffer).parent_path();
        }
        if (buffer.size() >= 32768)
            return {};
        buffer.resize(buffer.size() * 2);
    }
#else
    std::error_code error;
    const auto self = fs::read_symlink("/proc/self/exe", error);
    return error ? fs::path{} : self.parent_path();
#endif
}

GameData resolve_game_data(const GameDataRequest &request) {
    if (request.dat && request.font8)
        return {*request.dat, *request.font8, request.dat->parent_path(), false};
    std::vector<Candidate> candidates;
    if (request.data_dir)
        candidates.push_back({*request.data_dir, "--data"});
    else {
        if (request.environment_dir)
            candidates.push_back({*request.environment_dir, "MCR_DATA_DIR"});
        if (!request.executable_dir.empty()) {
            candidates.push_back({request.executable_dir / "data", "package data folder"});
            candidates.push_back({request.executable_dir, "package folder"});
        }
        if (!request.user_dir.empty())
            candidates.push_back({request.user_dir / "data", "per-user data folder"});
        if (!request.working_dir.empty())
            candidates.push_back({request.working_dir / "extracted" / "asphalt-duell",
                                  "checkout extracted folder"});
    }

    std::ostringstream searched;
    for (const auto &c : candidates) {
        // An explicit --dat overrides only the DAT; the candidate still
        // supplies fonts when no --font8 is given.
        std::optional<fs::path> dat = request.dat;
        if (!dat)
            dat = find_file(c.directory, "datfile.dat");
        std::optional<fs::path> font8 = request.font8;
        if (!font8)
            font8 = find_file(c.directory, "GDATA_CGSYSTEMFONT8.bin");
        if (!font8)
            font8 = find_file(c.directory / "resources", "GDATA_CGSYSTEMFONT8.bin");
        const auto executable = font8 ? std::nullopt : find_file(c.directory, "AsphaltDuell.exe");
        searched << "  " << display(c.directory) << " (" << c.label << "):"
                 << (dat ? " DAT found" : " no datfile.dat")
                 << (font8 ? ", fonts found" : executable ? ", AsphaltDuell.exe found"
                                                          : ", no AsphaltDuell.exe")
                 << '\n';
        if (!dat || (!font8 && !executable))
            continue;
        GameData result{*dat, {}, c.directory, false};
        if (font8) {
            result.font8 = *font8;
            return result;
        }
        const auto image = read_bounded(*executable, max_executable_size);
        if (!image) {
            searched << "    could not read " << display(*executable) << '\n';
            continue;
        }
        const auto big = extract_gdata_resource(*image, "CGSYSTEMFONT8");
        const auto small = extract_gdata_resource(*image, "CGSYSTEMFONT6");
        if (!big || !valid_font(*big)) {
            searched << "    " << display(*executable)
                     << " has no readable CGSYSTEMFONT8 resource\n";
            continue;
        }
        const auto cache = (request.user_dir.empty() ? fs::temp_directory_path()
                                                     : request.user_dir) /
                           "cache";
        std::error_code error;
        fs::create_directories(cache, error);
        const auto write = [&](const fs::path &path, std::span<const std::byte> bytes) {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char *>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()));
            return static_cast<bool>(out);
        };
        result.font8 = cache / "GDATA_CGSYSTEMFONT8.bin";
        if (!write(result.font8, *big)) {
            searched << "    could not write the font cache " << display(cache) << '\n';
            continue;
        }
        if (small && valid_font(*small))
            (void)write(cache / "GDATA_CGSYSTEMFONT6.bin", *small);
        result.fonts_extracted = true;
        return result;
    }

    std::ostringstream message;
    message << "Asphalt Duell game data was not found.\n\n"
            << "Copy datfile.dat and AsphaltDuell.exe from the root of your Asphalt Duell CD "
               "into the \"data\" folder next to the mini-car-racing executable, or start the "
               "game with --data <folder> (for example the mounted CD).\n\n"
            << "Searched:\n"
            << searched.str();
    throw GameDataMissing(message.str());
}

}  // namespace mcr::app

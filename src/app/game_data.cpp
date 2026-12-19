#include "mcr/app/game_data.hpp"

#include "mcr/app/installation.hpp"
#include "mcr/core/sha256.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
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

bool valid_font(std::span<const std::byte> bytes) {
    return formats::decode_system_font(bytes).has_value();
}

bool is_original(std::span<const std::byte> bytes) {
    return bytes.size() == original_executable.size &&
           sha256_hex(bytes) == original_executable.sha256;
}

// Replace a cached font only when its bytes differ, so that a second running
// game never reads a half-written file.
void refresh(const fs::path &path, std::span<const std::byte> bytes) {
    const auto current = platform::read_file(path, max_font_size);
    if (!current || !std::ranges::equal(*current, bytes)) platform::write_durable(path, bytes);
}

// Derive both fonts from the executable into the disposable cache.
fs::path cache_fonts(std::span<const std::byte> image, const fs::path &user_dir) {
    const auto big = extract_gdata_resource(image, "CGSYSTEMFONT8");
    const auto small = extract_gdata_resource(image, "CGSYSTEMFONT6");
    if (!big || !valid_font(*big))
        throw std::runtime_error("has no readable CGSYSTEMFONT8 resource");
    const auto cache = (user_dir.empty() ? fs::temp_directory_path() : user_dir) / "cache";
    fs::create_directories(cache);
    refresh(cache / "GDATA_CGSYSTEMFONT8.bin", *big);
    const auto second = cache / "GDATA_CGSYSTEMFONT6.bin";
    if (small && valid_font(*small)) {
        refresh(second, *small);
    } else {
        // Never pair this build's large font with another build's small one.
        std::error_code ignored;
        fs::remove(second, ignored);
    }
    return cache / "GDATA_CGSYSTEMFONT8.bin";
}

GameData resolve_installed(const GameDataRequest &request) {
    const auto &directory = *request.installed_dir;
    const auto damaged = [&](const std::string &what) {
        return GameDataMissing("This installation's copy of " + what + ".\n\nOpen Mini Car Racing "
                               "and choose Repair. Your drivers and saves are not affected.\n\n" +
                               platform::utf8(directory));
    };
    GameData result;
    result.origin = directory;
    result.dat = directory / original_dat.name;
    result.executable = directory / original_executable.name;
    std::error_code error;
    if (!fs::is_regular_file(result.dat, error) ||
        fs::file_size(result.dat, error) != original_dat.size)
        throw damaged("datfile.dat is missing or incomplete");
    const auto image = platform::read_file(result.executable, max_executable_size);
    if (!image) throw damaged("AsphaltDuell.exe is missing");
    if (!is_original(*image)) throw damaged("AsphaltDuell.exe is damaged");
    result.font8 = cache_fonts(*image, request.user_dir);
    result.fonts_extracted = true;
    return result;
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

bool is_original_executable(const fs::path &path) {
    const auto bytes = platform::read_file(path, original_executable.size);
    return bytes && is_original(*bytes);
}

GameData resolve_game_data(const GameDataRequest &request) {
    const bool chosen = request.data_dir || request.dat || request.font8;
    if (request.installed_dir && !chosen) return resolve_installed(request);

    // The executable that goes with the data in `directory`.
    const auto pinned = [&](const fs::path &directory) -> fs::path {
        if (request.executable) {
            if (!is_original_executable(*request.executable))
                throw GameDataMissing("--exe does not name the supported AsphaltDuell.exe.\n\n" +
                                      platform::utf8(*request.executable));
            return *request.executable;
        }
        if (const auto beside = find_file(directory, original_executable.name);
            beside && is_original_executable(*beside))
            return *beside;
        // A checkout keeps the executable apart from the extracted data.
        if (!request.installed_dir && !request.working_dir.empty()) {
            const auto checkout = request.working_dir / "original" / "asphalt-duell" /
                                  original_executable.name;
            if (is_original_executable(checkout)) return checkout;
        }
        return {};
    };
    const auto found = [&](fs::path dat, fs::path font8, const fs::path &directory,
                           bool extracted) {
        GameData result;
        result.dat = std::move(dat);
        result.font8 = std::move(font8);
        result.executable = pinned(directory);
        result.origin = directory;
        result.fonts_extracted = extracted;
        return result;
    };
    if (request.dat && request.font8)
        return found(*request.dat, *request.font8, request.dat->parent_path(), false);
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
        searched << "  " << platform::utf8(c.directory) << " (" << c.label << "):"
                 << (dat ? " DAT found" : " no datfile.dat")
                 << (font8 ? ", fonts found" : executable ? ", AsphaltDuell.exe found"
                                                          : ", no AsphaltDuell.exe")
                 << '\n';
        if (!dat || (!font8 && !executable))
            continue;
        if (font8) return found(*dat, *font8, c.directory, false);
        const auto image = platform::read_file(*executable, max_executable_size);
        if (!image) {
            searched << "    could not read " << platform::utf8(*executable) << '\n';
            continue;
        }
        try {
            return found(*dat, cache_fonts(*image, request.user_dir), c.directory, true);
        } catch (const GameDataMissing &) {
            throw;
        } catch (const std::exception &error) {
            searched << "    " << platform::utf8(*executable) << ": " << error.what() << '\n';
        }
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

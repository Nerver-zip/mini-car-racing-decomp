#include "mcr/launcher/originals.hpp"

#include "mcr/app/game_data.hpp"
#include "mcr/app/original_resources.hpp"
#include "mcr/launcher/iso9660.hpp"
#include "mcr/platform/file_reader.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#else
#include <cstdlib>
#endif

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

using Kind = LauncherError::Kind;

bool named(std::string_view file, std::string_view name) {
    return std::ranges::equal(file, name, [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) ==
               std::tolower(static_cast<unsigned char>(b));
    });
}

struct Found {
    std::vector<SourceFile> dat, executable;

    [[nodiscard]] bool empty() const noexcept { return dat.empty() && executable.empty(); }
    [[nodiscard]] std::vector<SourceFile> *wants(const DataRules &rules, std::string_view name) {
        return named(name, rules.dat.name)          ? &dat
               : named(name, rules.executable.name) ? &executable
                                                    : nullptr;
    }
};

[[noreturn]] void unreadable(const std::string &detail) {
    throw LauncherError(Kind::missing_source,
                        "The disc, folder or image could not be read. Check that it is still "
                        "connected and that you may open it, then try again.",
                        detail);
}

[[noreturn]] void unsupported(const std::string &message, const std::string &detail = {}) {
    throw LauncherError(Kind::unsupported_data, message, detail);
}

Found look_in(const DataRules &rules, const fs::path &directory) {
    Found result;
    std::error_code error;
    for (fs::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code failed;
        if (!it->is_regular_file(failed))
            continue;
        if (auto *files = result.wants(rules, platform::utf8(it->path().filename()))) {
            const auto size = it->file_size(failed);
            if (failed)
                unreadable(failed.message());
            files->push_back({it->path(), 0, size});
        }
    }
    return result;
}

Found look_in(const DataRules &rules, const fs::path &image,
              const std::vector<iso9660::Entry> &entries) {
    Found result;
    for (const auto &entry : entries) {
        auto *files = entry.folder ? nullptr : result.wants(rules, entry.name);
        if (!files)
            continue;
        if (!entry.contiguous)
            throw iso9660::Error(iso9660::Error::Kind::unsupported, "file in several parts");
        files->push_back({image, entry.offset, entry.size});
    }
    return result;
}

// Exactly one of each, with the expected sizes. The size alone already
// identifies most other editions, before a long copy.
Originals choose(const DataRules &rules, Found found, fs::path source) {
    if (found.empty())
        throw LauncherError(Kind::missing_source,
                            "Asphalt Duell was not found here. Choose the disc, its ISO image, or "
                            "the folder that contains datfile.dat and AsphaltDuell.exe.");
    if (found.dat.empty())
        throw LauncherError(Kind::missing_source,
                            "AsphaltDuell.exe is here, but datfile.dat is missing. Both files "
                            "from the disc are needed.");
    if (found.executable.empty())
        throw LauncherError(Kind::missing_source,
                            "datfile.dat is here, but AsphaltDuell.exe is missing. Both files "
                            "from the disc are needed.");
    if (found.dat.size() > 1 || found.executable.size() > 1)
        unsupported("The same game file is here more than once, with different upper and lower "
                    "case names. Choose a place with one copy.");
    const auto check_size = [](const SourceFile &file, const app::OriginalFile &expected) {
        if (file.size != expected.size)
            unsupported("This is not the supported edition, or the copy is incomplete. Mini Car "
                        "Racing needs both files from the English Asphalt Duell disc.",
                        std::string(expected.name) + " has " + std::to_string(file.size) +
                            " bytes");
    };
    check_size(found.dat[0], rules.dat);
    check_size(found.executable[0], rules.executable);
    return {std::move(found.dat[0]), std::move(found.executable[0]), std::move(source)};
}

const char *explain(iso9660::Error::Kind kind) {
    switch (kind) {
    case iso9660::Error::Kind::not_iso:
        return "This file is not an ISO disc image. Choose the .iso file, the disc, or the folder "
               "with both files. BIN/CUE, NRG and MDF images do not work.";
    case iso9660::Error::Kind::truncated:
        return "This disc image is incomplete: it ends before the files on it do. Copy it again, "
               "or make a new one from the disc.";
    case iso9660::Error::Kind::damaged:
        return "The list of files in this disc image is damaged. Copy it again, or make a new one "
               "from the disc.";
    case iso9660::Error::Kind::unsupported:
        break;
    }
    return "This kind of disc image cannot be read here. Open it with your system, then choose "
           "the disc that appears.";
}

Originals find_in_image(const DataRules &rules, const fs::path &path) {
    try {
        const auto bytes = platform::open_reader(path);
        const iso9660::Image image(*bytes);
        const auto entries = image.list(image.root());
        auto found = look_in(rules, path, entries);
        if (found.empty()) {
            const auto data = std::ranges::find_if(entries, [](const iso9660::Entry &entry) {
                return entry.folder && named(entry.name, "data");
            });
            if (data != entries.end())
                found = look_in(rules, path, image.list(*data));
        }
        if (!image.long_names() && !found.dat.empty() && found.executable.empty())
            throw iso9660::Error(iso9660::Error::Kind::unsupported, "shortened names");
        auto result = choose(rules, std::move(found), path);
        for (const auto *file : {&result.dat, &result.executable})
            if (file->offset > bytes->size() || file->size > bytes->size() - file->offset)
                throw iso9660::Error(iso9660::Error::Kind::truncated, "game file");
        return result;
    } catch (const platform::FileError &error) {
        unreadable(error.what());
    } catch (const iso9660::Error &error) {
        unsupported(explain(error.kind), error.what());
    }
}

DataState state_of(const fs::path &path, const app::OriginalFile &expected) {
    std::error_code error;
    const auto status = fs::symlink_status(path, error);
    if (!fs::exists(status))
        return DataState::missing;
    if (!fs::is_regular_file(status) || fs::file_size(path, error) != expected.size)
        return DataState::damaged;
    return DataState::good;
}

} // namespace

Originals find_originals(const DataRules &rules, const fs::path &chosen) {
    std::error_code error;
    auto directory = chosen;
    if (fs::is_regular_file(chosen, error)) {
        if (!Found{}.wants(rules, platform::utf8(chosen.filename())))
            return find_in_image(rules, chosen);
        directory = chosen.parent_path();
    }
    if (!fs::is_directory(directory, error))
        throw LauncherError(Kind::missing_source,
                            "That place is not available. If it is on a disc or USB drive, "
                            "connect it and try again.",
                            platform::utf8(directory));
    auto found = look_in(rules, directory);
    if (found.empty()) {
        auto inner = look_in(rules, directory / "data"); // an MCR-18 package
        if (!inner.empty()) {
            found = std::move(inner);
            directory /= "data";
        }
    }
    return choose(rules, std::move(found), std::move(directory));
}

std::vector<fs::path> suggest_sources(const DataRules &rules) {
    std::vector<fs::path> candidates;
    std::error_code error;
#ifdef _WIN32
    const auto drives = GetLogicalDrives();
    for (unsigned i = 0; i < 26; ++i) {
        if (!(drives & (1U << i)))
            continue;
        const std::wstring root{static_cast<wchar_t>(L'A' + i), L':', L'\\'};
        const auto type = GetDriveTypeW(root.c_str());
        if (type == DRIVE_CDROM || type == DRIVE_REMOVABLE)
            candidates.emplace_back(root);
    }
#else
    std::vector<fs::path> parents{"/media", "/mnt"};
    if (const char *user = std::getenv("USER"); user && *user) {
        parents.push_back(fs::path("/run/media") / user);
        parents.push_back(fs::path("/media") / user);
    }
    for (const auto &parent : parents)
        for (fs::directory_iterator it(parent, error), end; !error && it != end;
             it.increment(error))
            candidates.push_back(it->path());
#endif
    std::vector<fs::path> result;
    for (const auto &candidate : candidates) {
        try {
            (void)find_originals(rules, candidate);
            result.push_back(candidate);
        } catch (const LauncherError &) {
        }
    }
    return result;
}

void import_originals(const DataRules &rules, const Originals &source,
                      const Installation &installation, ProgressSink &progress) {
    const auto work = installation.new_work_folder();
    struct Cleanup {
        const fs::path &path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{work};
    const auto copy = [&](const SourceFile &from, const app::OriginalFile &expected,
                          const char *label) {
        progress.phase(label, expected.size);
        std::optional<std::string> hash;
        bool checking = false;
        try {
            const auto advance = [&](std::uint64_t done) {
                progress.advance(done);
                return true;
            };
            const auto bytes = platform::open_reader(from.file);
            hash = platform::store_copy(
                *bytes, from.offset, from.size, work / expected.name, advance, [&](auto done) {
                    if (!std::exchange(checking, true))
                        progress.phase("Checking the copied files", expected.size);
                    return advance(done);
                });
        } catch (const platform::FileError &error) {
            if (error.no_space())
                throw;
            std::error_code gone;
            if (error.path1() == from.file || !fs::exists(from.file, gone))
                throw LauncherError(Kind::missing_source,
                                    "The disc, folder or image stopped responding while it was "
                                    "read. Check it, then try again.",
                                    error.what());
            throw;
        }
        if (hash != expected.sha256)
            unsupported(std::string(expected.name) +
                            " has the right size but different contents. It may be modified, or "
                            "the disc may have a read error.",
                        *hash);
    };
    // The small file first: a wrong edition is refused within a moment.
    copy(source.executable, rules.executable, "Checking AsphaltDuell.exe");
    copy(source.dat, rules.dat, "Copying the game data");

    progress.phase("Storing the game data", 0, false);
    const auto base = installation.paths().original();
    fs::create_directories(base);
    // Each file is replaced in one step, and both copies are the canonical
    // ones, so an interruption between them still leaves usable files.
    for (const auto *file : {&rules.executable, &rules.dat}) {
        const auto to = base / file->name;
        platform::rename_durable(work / file->name, to);
#ifndef _WIN32
        fs::permissions(to, fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read);
#endif
    }
}

OriginalsState quick_check(const DataRules &rules, const app::InstallationPaths &paths) {
    return {state_of(paths.original() / rules.dat.name, rules.dat),
            state_of(paths.original() / rules.executable.name, rules.executable)};
}

OriginalsState full_check(const DataRules &rules, const app::InstallationPaths &paths,
                          ProgressSink &progress) {
    auto result = quick_check(rules, paths);
    const auto check = [&](DataState &state, const app::OriginalFile &file) {
        if (state != DataState::good)
            return;
        const auto hash =
            platform::hash_file(paths.original() / file.name, [&](std::uint64_t done) {
                progress.advance(done);
                return true;
            });
        if (hash != file.sha256)
            state = DataState::damaged;
    };
    progress.phase("Checking the original game files", rules.dat.size);
    check(result.executable, rules.executable);
    check(result.dat, rules.dat);
    return result;
}

const DataRules &canonical_rules() {
    static const DataRules rules{
        app::original_dat, app::original_executable,
        [](const app::InstallationPaths &paths, const fs::path &user_dir) {
            try {
                app::GameDataRequest request;
                request.installed_dir = paths.original();
                request.user_dir = user_dir;
                (void)app::check_original_resources(app::resolve_game_data(request));
            } catch (const std::exception &error) {
                throw LauncherError(Kind::damaged,
                                    "The stored game data could not be opened by the game.",
                                    error.what());
            }
        }};
    return rules;
}

} // namespace mcr::launcher

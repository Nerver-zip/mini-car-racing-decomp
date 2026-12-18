#include "mcr/launcher/originals.hpp"

#include "mcr/app/game_data.hpp"
#include "mcr/app/original_resources.hpp"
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

bool named(const fs::path &file, std::string_view name) {
    const auto text = platform::utf8(file.filename());
    return std::ranges::equal(text, name, [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) ==
               std::tolower(static_cast<unsigned char>(b));
    });
}

struct Found {
    std::vector<fs::path> dat, executable;
};

Found look_in(const DataRules &rules, const fs::path &directory) {
    Found result;
    std::error_code error;
    for (fs::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code kind;
        if (!it->is_regular_file(kind))
            continue;
        if (named(it->path(), rules.dat.name))
            result.dat.push_back(it->path());
        if (named(it->path(), rules.executable.name))
            result.executable.push_back(it->path());
    }
    return result;
}

[[noreturn]] void unsupported(const std::string &message, const std::string &detail = {}) {
    throw LauncherError(Kind::unsupported_data, message, detail);
}

// The size alone already identifies most other editions, before a long copy.
void check_size(const fs::path &path, const app::OriginalFile &expected) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        throw LauncherError(Kind::missing_source,
                            "The disc or folder could not be read. Check that it is still "
                            "connected, then try again.",
                            error.message());
    if (size != expected.size)
        unsupported("This is not the supported edition, or the copy is incomplete. Mini Car "
                    "Racing needs both files from the English Asphalt Duell disc.",
                    std::string(expected.name) + " has " + std::to_string(size) + " bytes");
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
    if (fs::is_regular_file(chosen, error))
        directory = chosen.parent_path();
    if (!fs::is_directory(directory, error))
        throw LauncherError(Kind::missing_source,
                            "That folder is not available. If it is on a disc or USB drive, "
                            "connect it and try again.",
                            platform::utf8(directory));
    auto found = look_in(rules, directory);
    if (found.dat.empty() && found.executable.empty()) {
        const auto inner = look_in(rules, directory / "data"); // an MCR-18 package
        if (!inner.dat.empty() || !inner.executable.empty())
            found = inner;
    }
    if (found.dat.empty() && found.executable.empty())
        throw LauncherError(Kind::missing_source,
                            "Asphalt Duell was not found here. Choose the disc, or the folder "
                            "that contains datfile.dat and AsphaltDuell.exe.");
    if (found.dat.empty())
        throw LauncherError(Kind::missing_source,
                            "AsphaltDuell.exe is here, but datfile.dat is missing. Both files "
                            "from the disc are needed.");
    if (found.executable.empty())
        throw LauncherError(Kind::missing_source,
                            "datfile.dat is here, but AsphaltDuell.exe is missing. Both files "
                            "from the disc are needed.");
    if (found.dat.size() > 1 || found.executable.size() > 1)
        unsupported("This folder has the same game file more than once, with different upper and "
                    "lower case names. Choose a folder with one copy.");
    check_size(found.dat[0], rules.dat);
    check_size(found.executable[0], rules.executable);
    return {found.dat[0], found.executable[0]};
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
    const auto copy = [&](const fs::path &from, const app::OriginalFile &expected,
                          const char *label) {
        progress.phase(label, expected.size);
        std::optional<std::string> hash;
        bool checking = false;
        try {
            const auto advance = [&](std::uint64_t done) {
                progress.advance(done);
                return true;
            };
            hash = platform::store_copy(from, work / expected.name, advance, [&](auto done) {
                if (!std::exchange(checking, true))
                    progress.phase("Checking the copied files", expected.size);
                return advance(done);
            });
        } catch (const platform::FileError &error) {
            if (error.no_space())
                throw;
            std::error_code gone;
            if (error.path1() == from || !fs::exists(from, gone))
                throw LauncherError(Kind::missing_source,
                                    "The disc or folder stopped responding while it was read. "
                                    "Check it, then try again.",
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

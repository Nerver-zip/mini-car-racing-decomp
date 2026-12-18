#include "mcr/platform/file_lock.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#ifndef _WIN32
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {
namespace fs = std::filesystem;
using namespace mcr::platform;
int failures = 0;
void check(bool ok, const char *what) {
    if (ok)
        return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}
std::size_t entries(const fs::path &directory) {
    return static_cast<std::size_t>(
        std::distance(fs::directory_iterator(directory), fs::directory_iterator()));
}
template <typename F> bool throws(F action) {
    try {
        action();
    } catch (const FileError &) {
        return true;
    }
    return false;
}

void files(const fs::path &root) {
    const auto target = root / from_utf8("réglages 日本.json");
    write_durable(target, std::string_view("one"));
    write_durable(target, std::string_view("second"));
    check(read_text(target, 64) == "second", "replaced as a whole");
    check(utf8(target).ends_with("réglages 日本.json"), "UTF-8 names");
    check(entries(root) == 1, "no temporary file is left");
    check(!read_text(target, 5), "the size limit is enforced");
    check(!read_text(root / "absent", 5), "an absent file has no contents");

    // Files of a killed process that had this process's number.
    const auto leftover = [&](int i) {
        auto path = target;
        path += ".tmp-" + std::to_string(process_id()) + "-" + std::to_string(i);
        return path;
    };
    for (int i = 0; i < 9; ++i)
        std::ofstream(leftover(i)) << "half";
    write_durable(target, std::string_view("after a crash"));
    write_durable(target, std::string_view("second"));
    check(read_text(target, 64) == "second", "leftovers of a killed process do not block");
    for (int i = 0; i < 9; ++i)
        fs::remove(leftover(i));

    fs::create_directory(root / "folder");
    check(throws([&] { write_durable(root / "folder", std::string_view("x")); }),
          "a folder is never replaced");
    check(fs::is_directory(root / "folder") && entries(root) == 2, "and nothing is left behind");
    check(throws([&] { write_durable(root / "no" / "such", std::string_view("x")); }),
          "a missing parent is an error");

    // A copy is independent of its source and reports what was stored.
    const std::string big(3'500'000, 'r');
    write_durable(root / "source", std::string_view(big));
    std::uint64_t seen = 0;
    const auto hash = store_copy(root / "source", root / "copy", [&](std::uint64_t done) {
        seen = done;
        return true;
    });
    check(hash && *hash == hash_file(root / "source") && seen == big.size(), "verified copy");
    std::ofstream(root / "source", std::ios::app) << "changed";
    check(*hash == hash_file(root / "copy"), "the copy does not follow its source");
    fs::remove(root / "source");
    check(fs::file_size(root / "copy") == big.size(), "the copy survives its source");
    check(throws([&] { (void)store_copy(root / "copy", target); }), "never overwrites");
    check(read_text(target, 64) == "second", "the existing file is untouched");
    check(!store_copy(root / "copy", root / "stopped", [](auto) { return false; }) &&
              !fs::exists(root / "stopped"),
          "a cancelled copy leaves nothing");
    check(!hash_file(root / "copy", [](auto) { return false; }), "a cancelled hash has no value");
    check(throws([&] { (void)hash_file(root / "absent"); }), "hashing an absent file fails");
#ifndef _WIN32
    fs::create_symlink(target, root / "link");
    check(throws([&] { (void)store_copy(root / "copy", root / "link"); }) &&
              read_text(target, 64) == "second",
          "a planted link is not written through");
#endif
    check(free_space(root / "not" / "there" / "yet") > 0, "free space of a future folder");
}

void locks(const fs::path &root) {
    using Mode = FileLock::Mode;
    const auto path = root / "lock";
    {
        const auto one = FileLock::try_lock(path, Mode::shared);
        const auto two = FileLock::try_lock(path, Mode::shared);
        check(one && two, "readers share");
        check(!FileLock::try_lock(path, Mode::exclusive), "a writer waits for readers");
    }
    auto writer = FileLock::try_lock(path, Mode::exclusive);
    check(writer.has_value(), "free after the readers left");
    check(!FileLock::try_lock(path, Mode::shared), "readers wait for the writer");
    auto moved = std::move(*writer);
    check(!FileLock::try_lock(path, Mode::shared), "a moved lock is still held");
    writer.reset();
    check(!FileLock::try_lock(path, Mode::shared), "the moved-from lock releases nothing");
    check(!FileLock::wait_lock(path, Mode::shared, std::chrono::milliseconds(60)),
          "waiting has an end");
#ifndef _WIN32
    // A crash releases the lock.
    const auto crash = root / "crash";
    int ready[2];
    check(pipe(ready) == 0, "pipe");
    const auto child = fork();
    if (child == 0) {
        const auto held = FileLock::try_lock(crash, Mode::exclusive);
        (void)!write(ready[1], held ? "y" : "n", 1);
        for (;;)
            pause();
    }
    char held = 0;
    check(read(ready[0], &held, 1) == 1 && held == 'y', "child holds the lock");
    check(!FileLock::try_lock(crash, Mode::shared), "held across processes");
    kill(child, SIGKILL);
    check(FileLock::wait_lock(crash, Mode::exclusive, std::chrono::seconds(10)).has_value(),
          "released by a crash");
    waitpid(child, nullptr, 0);
#endif
}
} // namespace

int main() {
    const auto root =
        fs::temp_directory_path() / ("mcr-files-test-" + std::to_string(process_id()));
    fs::remove_all(root);
    fs::create_directories(root / "files");
    files(root / "files");
    locks(root);
    fs::remove_all(root);
    return failures ? 1 : 0;
}

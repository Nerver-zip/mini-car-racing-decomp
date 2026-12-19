#include "mcr/platform/file_lock.hpp"

#include "mcr/platform/files.hpp"

#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace mcr::platform {

std::optional<FileLock> FileLock::try_lock(const std::filesystem::path &path, Mode mode) {
#ifdef _WIN32
    const auto handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        throw FileError("could not open the lock", path,
                        {static_cast<int>(GetLastError()), std::system_category()});
    OVERLAPPED region{};
    const DWORD flags =
        LOCKFILE_FAIL_IMMEDIATELY | (mode == Mode::exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0U);
    if (LockFileEx(handle, flags, 0, 1, 0, &region))
        return FileLock(reinterpret_cast<std::intptr_t>(handle));
    const auto code = GetLastError();
    CloseHandle(handle);
    if (code == ERROR_LOCK_VIOLATION || code == ERROR_IO_PENDING)
        return std::nullopt;
    throw FileError("could not lock", path, {static_cast<int>(code), std::system_category()});
#else
    int descriptor = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    // A shared lock also works on a read-only installation.
    if (descriptor < 0 && mode == Mode::shared)
        descriptor = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (descriptor < 0)
        throw FileError("could not open the lock", path, {errno, std::generic_category()});
    if (::flock(descriptor, (mode == Mode::exclusive ? LOCK_EX : LOCK_SH) | LOCK_NB) == 0)
        return FileLock(descriptor);
    const int code = errno;
    ::close(descriptor);
    if (code == EWOULDBLOCK)
        return std::nullopt;
    throw FileError("could not lock", path, {code, std::generic_category()});
#endif
}

std::optional<FileLock> FileLock::wait_lock(const std::filesystem::path &path, Mode mode,
                                            std::chrono::milliseconds patience) {
    const auto end = std::chrono::steady_clock::now() + patience;
    while (true) {
        auto lock = try_lock(path, mode);
        if (lock || std::chrono::steady_clock::now() >= end)
            return lock;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

FileLock::FileLock(FileLock &&other) noexcept : handle_(std::exchange(other.handle_, -1)) {}

FileLock &FileLock::operator=(FileLock &&other) noexcept {
    if (this != &other) {
        release();
        handle_ = std::exchange(other.handle_, -1);
    }
    return *this;
}

FileLock::~FileLock() { release(); }

void FileLock::release() noexcept {
    if (handle_ == -1)
        return;
#ifdef _WIN32
    CloseHandle(reinterpret_cast<HANDLE>(handle_)); // also unlocks
#else
    ::close(static_cast<int>(handle_));
#endif
    handle_ = -1;
}

} // namespace mcr::platform

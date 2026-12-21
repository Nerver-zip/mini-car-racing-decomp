#include "mcr/platform/files.hpp"

#include "mcr/platform/file_reader.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#ifndef NOMINMAX
#define NOMINMAX 1
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace mcr::platform {
namespace fs = std::filesystem;
namespace {

constexpr std::size_t chunk_size = std::size_t{1} << 20U;

std::error_code last_error() noexcept {
#ifdef _WIN32
    return {static_cast<int>(GetLastError()), std::system_category()};
#else
    return {errno, std::generic_category()};
#endif
}

[[noreturn]] void fail(const char *what, const fs::path &path, std::error_code code) {
    throw FileError(what, path, code ? code : std::make_error_code(std::errc::io_error));
}

// One native handle, so a write error or a full disk reports its real cause
// and the data can be flushed before it is renamed into place.
class File {
  public:
    enum class Mode { read, create };
    File(const fs::path &path, Mode mode) : path_(path) {
#ifdef _WIN32
        // A reader must not disturb, or be refused by, a program that is
        // still writing, such as a game that reports its start.
        constexpr DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
        handle_ = CreateFileW(
            path.c_str(), mode == Mode::read ? GENERIC_READ : GENERIC_WRITE,
            mode == Mode::read ? share : 0, nullptr,
            mode == Mode::read ? OPEN_EXISTING : CREATE_NEW,
            mode == Mode::read ? FILE_FLAG_SEQUENTIAL_SCAN : FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE)
            fail("could not open", path, last_error());
#else
        // O_EXCL also refuses a symbolic link planted at the new name.
        descriptor_ = mode == Mode::read
                          ? ::open(path.c_str(), O_RDONLY | O_CLOEXEC)
                          : ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
        if (descriptor_ < 0)
            fail("could not open", path, last_error());
#endif
    }
    ~File() { close(); }
    File(const File &) = delete;
    File &operator=(const File &) = delete;

    std::size_t read(std::span<std::byte> into) {
#ifdef _WIN32
        DWORD count = 0;
        if (!ReadFile(handle_, into.data(), static_cast<DWORD>(into.size()), &count, nullptr))
            fail("could not read", path_, last_error());
        return count;
#else
        for (;;) {
            const auto count = ::read(descriptor_, into.data(), into.size());
            if (count >= 0)
                return static_cast<std::size_t>(count);
            if (errno != EINTR)
                fail("could not read", path_, last_error());
        }
#endif
    }
    void seek(std::uint64_t offset) {
#ifdef _WIN32
        LARGE_INTEGER to;
        to.QuadPart = static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(handle_, to, nullptr, FILE_BEGIN))
            fail("could not read", path_, last_error());
#else
        if (::lseek(descriptor_, static_cast<off_t>(offset), SEEK_SET) < 0)
            fail("could not read", path_, last_error());
#endif
    }
    void write(std::span<const std::byte> bytes) {
        while (!bytes.empty()) {
#ifdef _WIN32
            DWORD count = 0;
            const auto size = static_cast<DWORD>(std::min(bytes.size(), chunk_size));
            if (!WriteFile(handle_, bytes.data(), size, &count, nullptr))
                fail("could not write", path_, last_error());
#else
            const auto count = ::write(descriptor_, bytes.data(), bytes.size());
            if (count < 0) {
                if (errno == EINTR)
                    continue;
                fail("could not write", path_, last_error());
            }
#endif
            bytes = bytes.subspan(static_cast<std::size_t>(count));
        }
    }
    void sync() {
#ifdef _WIN32
        if (!FlushFileBuffers(handle_))
            fail("could not flush", path_, last_error());
#else
        if (::fsync(descriptor_) != 0)
            fail("could not flush", path_, last_error());
#endif
    }
    // Make the next reader fetch the stored bytes instead of our own pages.
    void drop_cache() noexcept {
#ifdef __linux__
        (void)::posix_fadvise(descriptor_, 0, 0, POSIX_FADV_DONTNEED);
#endif
    }
    void close() noexcept {
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE)
            CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
#else
        if (descriptor_ >= 0)
            ::close(descriptor_);
        descriptor_ = -1;
#endif
    }

  private:
    fs::path path_;
#ifdef _WIN32
    HANDLE handle_{INVALID_HANDLE_VALUE};
#else
    int descriptor_{-1};
#endif
};

fs::path temporary_beside(const fs::path &path) {
    static std::atomic<unsigned> counter{0};
    auto name = path.filename();
    name += ".tmp-" + std::to_string(process_id()) + "-" + std::to_string(counter++);
    return path.parent_path() / name;
}

} // namespace

bool FileError::no_space() const noexcept {
#ifdef _WIN32
    return code().value() == ERROR_DISK_FULL || code().value() == ERROR_HANDLE_DISK_FULL;
#else
    return code() == std::errc::no_space_on_device || code().value() == EDQUOT;
#endif
}

bool FileError::denied() const noexcept {
#ifdef _WIN32
    return code().value() == ERROR_ACCESS_DENIED || code().value() == ERROR_WRITE_PROTECT;
#else
    return code() == std::errc::permission_denied || code() == std::errc::operation_not_permitted ||
           code() == std::errc::read_only_file_system;
#endif
}

std::string utf8(const fs::path &path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char *>(text.data()), text.size()};
}

fs::path from_utf8(std::string_view text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

bool distinct_paths(const fs::path &a, const fs::path &b) {
    std::error_code error;
    if (fs::exists(a, error) && fs::exists(b, error))
        return !fs::equivalent(a, b, error) && !error; // includes hard links
    if (error)
        return false;
    // A linked user directory may have two names long before the first
    // save creates its subdirectory. Resolve as far as the filesystem goes.
    auto left = fs::weakly_canonical(a, error);
    if (error)
        return false;
    auto right = fs::weakly_canonical(b, error);
    if (error)
        return false;
#ifdef _WIN32
    const int order = CompareStringOrdinal(left.make_preferred().c_str(), -1,
                                           right.make_preferred().c_str(), -1, TRUE);
    return order == CSTR_LESS_THAN || order == CSTR_GREATER_THAN;
#else
    return left != right;
#endif
}

std::optional<std::vector<std::byte>> read_file(const fs::path &path, std::uint64_t limit) {
    std::error_code error;
    if (!fs::is_regular_file(path, error))
        return std::nullopt;
    const auto size = fs::file_size(path, error);
    if (error || size > limit)
        return std::nullopt;
    try {
        File file(path, File::Mode::read);
        std::vector<std::byte> bytes(static_cast<std::size_t>(size));
        std::size_t at = 0;
        while (at < bytes.size()) {
            const auto count = file.read(std::span(bytes).subspan(at));
            if (count == 0)
                return std::nullopt;
            at += count;
        }
        return bytes;
    } catch (const FileError &) {
        return std::nullopt;
    }
}

std::vector<std::byte> read_range(const fs::path &path, std::uint64_t offset, std::uint64_t size) {
    File file(path, File::Mode::read);
    file.seek(offset);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    std::size_t at = 0;
    while (at < bytes.size()) {
        const auto count = file.read(std::span(bytes).subspan(at));
        if (count == 0)
            fail("unexpected end of", path, {});
        at += count;
    }
    return bytes;
}

std::optional<std::string> read_text(const fs::path &path, std::uint64_t limit) {
    const auto bytes = read_file(path, limit);
    if (!bytes)
        return std::nullopt;
    return std::string(reinterpret_cast<const char *>(bytes->data()), bytes->size());
}

void sync_file(const fs::path &path) {
#ifdef _WIN32
    const auto handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        fail("could not flush", path, last_error());
    const bool flushed = FlushFileBuffers(handle);
    const auto code = last_error();
    CloseHandle(handle);
    if (!flushed)
        fail("could not flush", path, code);
#else
    File(path, File::Mode::read).sync();
#endif
}

void sync_directory(const fs::path &path) noexcept {
#ifdef _WIN32
    (void)path; // NTFS journals its metadata; directories cannot be flushed.
#else
    const int descriptor =
        ::open(path.empty() ? "." : path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (descriptor < 0)
        return;
    (void)::fsync(descriptor);
    ::close(descriptor);
#endif
}

void rename_durable(const fs::path &from, const fs::path &to) {
    std::error_code error;
    if (fs::is_directory(fs::symlink_status(to, error)))
        fail("will not replace a folder", to, std::make_error_code(std::errc::file_exists));
#ifdef _WIN32
    // A scanner, or a program that has only just ended, holds files for a
    // moment. Wait up to about five seconds.
    for (unsigned attempt = 0;; ++attempt) {
        if (MoveFileExW(from.c_str(), to.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return;
        const auto code = GetLastError();
        const bool busy = code == ERROR_SHARING_VIOLATION || code == ERROR_ACCESS_DENIED ||
                          code == ERROR_LOCK_VIOLATION;
        if (!busy || attempt == 40)
            fail("could not rename", from, {static_cast<int>(code), std::system_category()});
        Sleep(std::min(25U + attempt * 5U, 150U));
    }
#else
    if (::rename(from.c_str(), to.c_str()) != 0)
        fail("could not rename", from, last_error());
    sync_directory(to.parent_path());
    if (from.parent_path() != to.parent_path())
        sync_directory(from.parent_path());
#endif
}

void write_durable(const fs::path &path, std::span<const std::byte> bytes) {
    // A killed process leaves its temporary file, and a later process can have
    // the same number, after a restart or in a container. Take the next name.
    std::optional<File> file;
    fs::path temporary;
    for (unsigned attempt = 0; !file; ++attempt) {
        temporary = temporary_beside(path);
        try {
            file.emplace(temporary, File::Mode::create);
        } catch (const FileError &error) {
            if (error.code() != std::errc::file_exists || attempt == 100)
                throw;
        }
    }
    std::error_code ignored;
    try {
        file->write(bytes);
        file->sync();
        file->close();
        rename_durable(temporary, path);
    } catch (...) {
        fs::remove(temporary, ignored);
        throw;
    }
}

void write_durable(const fs::path &path, std::string_view text) {
    write_durable(path, std::as_bytes(std::span(text.data(), text.size())));
}

std::optional<std::string> hash_file(const fs::path &path, const Progress &progress) {
    File file(path, File::Mode::read);
    std::vector<std::byte> buffer(chunk_size);
    Sha256 hash;
    std::uint64_t done = 0;
    while (const auto count = file.read(buffer)) {
        hash.update(std::span(buffer).first(count));
        done += count;
        if (progress && !progress(done))
            return std::nullopt;
    }
    return to_hex(hash.finish());
}

std::optional<std::string> store_copy(const fs::path &from, const fs::path &to,
                                      const Progress &progress, const Progress &checking) {
    const auto source = open_reader(from);
    return store_copy(*source, 0, source->size(), to, progress, checking);
}

std::optional<std::string> store_copy(const ByteReader &from, std::uint64_t offset,
                                      std::uint64_t size, const fs::path &to,
                                      const Progress &progress, const Progress &checking) {
    std::error_code ignored;
    try {
        {
            File target(to, File::Mode::create);
            std::vector<std::byte> buffer(chunk_size);
            for (std::uint64_t done = 0; done < size;) {
                const auto part = std::span(buffer).first(
                    static_cast<std::size_t>(std::min<std::uint64_t>(chunk_size, size - done)));
                from.read(offset + done, part);
                target.write(part);
                done += part.size();
                if (progress && !progress(done)) {
                    target.close();
                    fs::remove(to, ignored);
                    return std::nullopt;
                }
            }
            target.sync();
            target.drop_cache();
        }
        auto hash = hash_file(to, checking);
        if (!hash)
            fs::remove(to, ignored);
        return hash;
    } catch (const FileError &error) {
        // Remove only a file this call created.
        if (error.code() != std::errc::file_exists)
            fs::remove(to, ignored);
        throw;
    }
}

std::uint64_t free_space(const fs::path &path) {
    std::error_code error;
    auto at = fs::absolute(path, error);
    while (!at.empty() && !fs::exists(at, error) && at != at.parent_path())
        at = at.parent_path();
    const auto space = fs::space(at, error);
    if (error)
        fail("could not read the free space", at, error);
    return space.available;
}

unsigned long process_id() noexcept {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

} // namespace mcr::platform

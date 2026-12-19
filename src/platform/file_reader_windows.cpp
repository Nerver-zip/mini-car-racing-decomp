#include "mcr/platform/file_reader.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#ifndef NOMINMAX
#define NOMINMAX 1
#endif
#include <windows.h>

namespace mcr::platform {
namespace {

class WindowsFile final : public ByteReader {
  public:
    explicit WindowsFile(const std::filesystem::path &path)
        : path_(path),
          handle_(CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)) {
        if (handle_ == INVALID_HANDLE_VALUE)
            fail("could not open", GetLastError());
        LARGE_INTEGER size;
        if (!GetFileSizeEx(handle_, &size)) {
            const auto code = GetLastError();
            CloseHandle(handle_);
            fail("could not read", code);
        }
        size_ = static_cast<std::uint64_t>(size.QuadPart);
    }
    ~WindowsFile() override { CloseHandle(handle_); }
    WindowsFile(const WindowsFile &) = delete;
    WindowsFile &operator=(const WindowsFile &) = delete;

    std::uint64_t size() const noexcept override { return size_; }
    void read(std::uint64_t offset, std::span<std::byte> into) const override {
        while (!into.empty()) {
            OVERLAPPED place{};
            place.Offset = static_cast<DWORD>(offset);
            place.OffsetHigh = static_cast<DWORD>(offset >> 32U);
            const auto wanted = static_cast<DWORD>(std::min(into.size(), std::size_t{1} << 20U));
            DWORD count = 0;
            // This handle is synchronous: the call returns when it has read.
            if (!ReadFile(handle_, into.data(), wanted, &count, &place))
                fail("could not read", GetLastError());
            if (count == 0)
                fail("unexpected end of", ERROR_HANDLE_EOF);
            into = into.subspan(count);
            offset += count;
        }
    }

  private:
    [[noreturn]] void fail(const char *what, DWORD code) const {
        throw FileError(what, path_,
                        std::error_code(static_cast<int>(code), std::system_category()));
    }
    std::filesystem::path path_;
    HANDLE handle_;
    std::uint64_t size_{};
};

} // namespace

std::unique_ptr<ByteReader> open_reader(const std::filesystem::path &path) {
    return std::make_unique<WindowsFile>(path);
}

} // namespace mcr::platform

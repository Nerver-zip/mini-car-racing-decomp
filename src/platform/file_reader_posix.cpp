#include "mcr/platform/file_reader.hpp"
#include "mcr/platform/files.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace mcr::platform {
namespace {

class PosixFile final : public ByteReader {
  public:
    explicit PosixFile(const std::filesystem::path &path)
        : path_(path), descriptor_(::open(path.c_str(), O_RDONLY | O_CLOEXEC)) {
        if (descriptor_ < 0)
            fail("could not open", errno);
        struct stat status{};
        if (::fstat(descriptor_, &status) != 0) {
            const int code = errno;
            ::close(descriptor_);
            fail("could not read", code);
        }
        size_ = static_cast<std::uint64_t>(status.st_size);
    }
    ~PosixFile() override { ::close(descriptor_); }
    PosixFile(const PosixFile &) = delete;
    PosixFile &operator=(const PosixFile &) = delete;

    std::uint64_t size() const noexcept override { return size_; }
    void read(std::uint64_t offset, std::span<std::byte> into) const override {
        while (!into.empty()) {
            const auto count =
                ::pread(descriptor_, into.data(), into.size(), static_cast<off_t>(offset));
            if (count < 0 && errno == EINTR)
                continue;
            if (count < 0)
                fail("could not read", errno);
            if (count == 0)
                fail("unexpected end of", EIO);
            into = into.subspan(static_cast<std::size_t>(count));
            offset += static_cast<std::uint64_t>(count);
        }
    }

  private:
    [[noreturn]] void fail(const char *what, int code) const {
        throw FileError(what, path_, std::error_code(code, std::generic_category()));
    }
    std::filesystem::path path_;
    int descriptor_;
    std::uint64_t size_{};
};

} // namespace

std::unique_ptr<ByteReader> open_reader(const std::filesystem::path &path) {
    return std::make_unique<PosixFile>(path);
}

} // namespace mcr::platform

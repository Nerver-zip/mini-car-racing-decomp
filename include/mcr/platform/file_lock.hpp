#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>

namespace mcr::platform {

// An advisory lock between processes, released by the system when its owner
// exits or crashes, so it cannot become stale. The file itself stays.
class FileLock {
  public:
    enum class Mode { shared, exclusive };
    // nullopt while another process holds a conflicting lock. Throws
    // FileError when the lock file cannot be opened at all.
    [[nodiscard]] static std::optional<FileLock> try_lock(const std::filesystem::path &path,
                                                          Mode mode);
    // The same, but waits. A process that was killed keeps its locks until the
    // system has finished its last write.
    [[nodiscard]] static std::optional<FileLock>
    wait_lock(const std::filesystem::path &path, Mode mode, std::chrono::milliseconds patience);
    FileLock(FileLock &&other) noexcept;
    FileLock &operator=(FileLock &&other) noexcept;
    ~FileLock();

  private:
    explicit FileLock(std::intptr_t handle) noexcept : handle_(handle) {}
    void release() noexcept;
    std::intptr_t handle_{-1};
};

} // namespace mcr::platform

#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace mcr::platform {

// A child started by the system's own process call with separate arguments.
// No shell is involved, so spaces and Unicode need no quoting by callers.
struct ProcessOptions {
    std::filesystem::path program;
    std::vector<std::string> arguments; // UTF-8, without the program itself
    std::filesystem::path directory;    // working directory
    // Receives standard output and error; discarded when empty.
    std::filesystem::path output;
};

class Process {
  public:
    // Throws FileError when the program cannot be started at all.
    [[nodiscard]] static Process start(const ProcessOptions &options);
    Process(Process &&other) noexcept;
    Process &operator=(Process &&other) noexcept;
    // The child keeps running: closing the launcher never ends a race.
    ~Process();

    // The exit code once it ended; a crash gives a nonzero code.
    [[nodiscard]] std::optional<int> poll();
    [[nodiscard]] std::optional<int> wait_for(std::chrono::milliseconds limit);
    // Ask the program to stop, then end it if it does not within a second.
    void stop();
    // End it at once, for programs that may be interrupted at any point.
    void kill();
    [[nodiscard]] unsigned long id() const noexcept { return id_; }

  private:
    Process() = default;
    std::intptr_t handle_{};
    unsigned long id_{};
    std::optional<int> code_;
};

} // namespace mcr::platform

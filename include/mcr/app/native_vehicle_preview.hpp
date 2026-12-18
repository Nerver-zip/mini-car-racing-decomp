#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace mcr::app {

// Platform adapter around the existing picker-camera renderer. The rendering
// remains a documented approximation until compared at a matching angle.
class NativeVehiclePreview {
public:
    // The executable supplies the wheel texture; empty leaves wheels flat.
    NativeVehiclePreview(const std::filesystem::path& dat_path,
                         const std::filesystem::path& executable_path);
    ~NativeVehiclePreview();
    NativeVehiclePreview(const NativeVehiclePreview&) = delete;
    NativeVehiclePreview& operator=(const NativeVehiclePreview&) = delete;
    [[nodiscard]] std::vector<std::uint8_t> frame(std::size_t model,
                                                  std::int32_t paint,
                                                  double degrees);
    static constexpr int width = 171;
    static constexpr int height = 93;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mcr::app

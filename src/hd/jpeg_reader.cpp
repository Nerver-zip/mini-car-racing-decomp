#include "mcr/hd/jpeg.hpp"

#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 16384
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace mcr::hd {

Rgb8Image read_jpeg(std::span<const std::byte> bytes, int width, int height) {
    if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::runtime_error("JPEG picture is too large");
    const auto *data = reinterpret_cast<const stbi_uc *>(bytes.data());
    const int size = static_cast<int>(bytes.size());
    int w = 0, h = 0, channels = 0;
    if (!stbi_info_from_memory(data, size, &w, &h, &channels) || w != width || h != height)
        throw std::runtime_error("not a JPEG picture of the expected size");
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(data, size, &w, &h, &channels, 3), &stbi_image_free);
    if (!pixels) throw std::runtime_error(std::string("JPEG picture: ") + stbi_failure_reason());
    return {w, h, {pixels.get(), pixels.get() + static_cast<std::ptrdiff_t>(w) * h * 3}};
}

} // namespace mcr::hd

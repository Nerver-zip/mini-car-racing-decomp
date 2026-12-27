#include "mcr/hd/jpeg.hpp"

#include <stdexcept>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace mcr::hd {

std::vector<std::byte> write_jpeg(const Rgb8Image &picture, int quality) {
    std::vector<std::byte> result;
    const auto add = [](void *to, void *data, int size) {
        const auto *from = static_cast<const std::byte *>(data);
        auto &bytes = *static_cast<std::vector<std::byte> *>(to);
        bytes.insert(bytes.end(), from, from + size);
    };
    if (picture.width < 1 || picture.height < 1 || quality < 1 || quality > 100 ||
        picture.rgb.size() != static_cast<std::size_t>(picture.width) *
                                  static_cast<std::size_t>(picture.height) * 3U ||
        !stbi_write_jpg_to_func(add, &result, picture.width, picture.height, 3, picture.rgb.data(),
                                quality))
        throw std::invalid_argument("picture cannot be stored as JPEG");
    return result;
}

} // namespace mcr::hd

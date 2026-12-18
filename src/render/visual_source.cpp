#include "mcr/render/visual_source.hpp"

#include "mcr/core/sha256.hpp"

#include <algorithm>
#include <utility>

namespace mcr::render {
namespace {

constexpr int largest_side = 8192;

bool usable(const DerivedVisual &found, const VisualId &wanted, Extent logical) {
    const auto [width, height] = found.image.size;
    return found.source == wanted && width > 0 && height > 0 && width <= largest_side &&
           height <= largest_side &&
           static_cast<std::int64_t>(width) * logical.height ==
               static_cast<std::int64_t>(height) * logical.width &&
           found.image.rgb565.size() ==
               static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
}

// The mean of the source pixels under each target pixel, or the nearest one
// when the source is smaller.
VisualImage bring_to(const VisualImage &from, Extent size) {
    if (from.size == size)
        return from;
    VisualImage to{size, {}};
    to.rgb565.reserve(static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height));
    const auto edge = [](int at, int source, int target) {
        return static_cast<int>(static_cast<std::int64_t>(at) * source / target);
    };
    for (int y = 0; y < size.height; ++y) {
        const int top = edge(y, from.size.height, size.height);
        const int bottom = std::max(top + 1, edge(y + 1, from.size.height, size.height));
        for (int x = 0; x < size.width; ++x) {
            const int left = edge(x, from.size.width, size.width);
            const int right = std::max(left + 1, edge(x + 1, from.size.width, size.width));
            std::uint32_t red = 0, green = 0, blue = 0, count = 0;
            for (int v = top; v < bottom; ++v) {
                for (int u = left; u < right; ++u) {
                    const std::uint32_t pixel =
                        from.rgb565[static_cast<std::size_t>(v) *
                                        static_cast<std::size_t>(from.size.width) +
                                    static_cast<std::size_t>(u)];
                    red += pixel >> 11U;
                    green += pixel >> 5U & 63U;
                    blue += pixel & 31U;
                    ++count;
                }
            }
            const auto mean = [count](std::uint32_t sum) { return (sum + count / 2U) / count; };
            to.rgb565.push_back(
                static_cast<std::uint16_t>(mean(red) << 11U | mean(green) << 5U | mean(blue)));
        }
    }
    return to;
}

} // namespace

VisualImage resolve_visual(VisualSource *source, std::uint32_t resource,
                           std::span<const std::byte> original, VisualImage base) {
    if (source == nullptr)
        return base;
    const VisualId wanted{resource, sha256_hex(original)};
    const auto found = source->find(wanted, base.size);
    return found && usable(*found, wanted, base.size) ? bring_to(found->image, base.size)
                                                      : std::move(base);
}

} // namespace mcr::render

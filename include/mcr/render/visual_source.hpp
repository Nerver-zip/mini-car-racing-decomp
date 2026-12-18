#pragma once

#include "mcr/render/presentation.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mcr::render {

// Which original picture a screen asks for. Physics, collision, navigation
// and LAN content checks read the DAT themselves and never come through here.
struct VisualId {
    std::uint32_t resource{}; // DAT entry
    std::string base_sha256;  // of that entry's original bytes
    friend bool operator==(const VisualId &, const VisualId &) = default;
};

struct VisualImage {
    Extent size;
    std::vector<std::uint16_t> rgb565;
};

// A derived picture as its maker describes it. It is used only when it was
// made from the very bytes that the game would otherwise draw.
struct DerivedVisual {
    VisualId source;
    VisualImage image;
};

// Optional alternate artwork. The game ships without one; docs/ARCHITECTURE.md
// describes what could implement it.
class VisualSource {
  public:
    virtual ~VisualSource() = default;
    // Nothing when it has no picture, or cannot read it.
    [[nodiscard]] virtual std::optional<DerivedVisual> find(const VisualId &id, Extent logical) = 0;
};

// The picture to draw in a `base.size` area: the derived one brought to that
// area, or the base when there is none, it is stale, damaged or of another
// shape. The result always has the size of the base, so layout, anchors and
// hit testing cannot change.
[[nodiscard]] VisualImage resolve_visual(VisualSource *source, std::uint32_t resource,
                                         std::span<const std::byte> original, VisualImage base);

} // namespace mcr::render

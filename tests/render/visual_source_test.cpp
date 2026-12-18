// Alternate artwork for a real menu scene, from a synthetic provider.
#include "mcr/app/frontend_scene.hpp"
#include "mcr/core/sha256.hpp"
#include "mcr/render/presentation.hpp"
#include "mcr/render/visual_source.hpp"

#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace {
using namespace mcr;

int failures = 0;
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            std::cerr << __FILE__ << ':' << __LINE__ << " CHECK failed: " #condition "\n";         \
            ++failures;                                                                            \
        }                                                                                          \
    } while (false)

constexpr std::uint16_t red = 0xf800U, green = 0x07e0U, blue = 0x001fU;

// A 640x480 scene in the original's encoding: red above, green below.
std::vector<std::byte> scene(bool swapped = false) {
    std::vector<std::byte> bytes;
    const auto u16 = [&](unsigned value) {
        bytes.push_back(static_cast<std::byte>(value & 0xffU));
        bytes.push_back(static_cast<std::byte>(value >> 8U));
    };
    const auto u32 = [&](unsigned value) { u16(value & 0xffffU), u16(value >> 16U); };
    u32(1U), u32(640U), u32(480U), u32(22U + 4U + 640U * 480U * 2U), u32(0U);
    u16(2U), u16(swapped ? green : red), u16(swapped ? red : green);
    for (unsigned i = 0; i < 640U * 480U; ++i)
        u16(i / (640U * 240U));
    return bytes;
}

// What a local generator could be: pictures keyed by everything that went
// into them, each with a digest of its pixels.
class SyntheticVisuals final : public render::VisualSource {
  public:
    struct Entry {
        render::DerivedVisual visual;
        std::string pixels_sha256;
    };
    std::string recipe = "stripes 1 strength=3"; // algorithm, version, parameters
    int density = 2;
    std::map<std::string, Entry> cache;

    static std::string digest(const std::vector<std::uint16_t> &pixels) {
        return sha256_hex(std::as_bytes(std::span(pixels)));
    }
    std::string key(const render::VisualId &id, render::Extent size) const {
        return id.base_sha256 + ' ' + std::to_string(id.resource) + ' ' + recipe + ' ' +
               std::to_string(size.width) + 'x' + std::to_string(size.height) + " rgb565";
    }
    void generate(const render::VisualId &id, render::Extent logical) {
        const render::Extent size{logical.width * density, logical.height * density};
        render::VisualImage image{size, {}};
        for (int i = 0; i < size.width * size.height; ++i)
            image.rgb565.push_back(i % size.width < size.width / 2 ? blue : red);
        const auto sum = digest(image.rgb565);
        cache[key(id, size)] = {{id, std::move(image)}, sum};
    }
    std::optional<render::DerivedVisual> find(const render::VisualId &id,
                                              render::Extent logical) override {
        const auto found = cache.find(key(id, {logical.width * density, logical.height * density}));
        if (found == cache.end() ||
            digest(found->second.visual.image.rgb565) != found->second.pixels_sha256)
            return std::nullopt;
        return found->second.visual;
    }
};

} // namespace

int main() {
    const auto original = scene();
    const auto before = original;
    const auto base = app::decode_frontend_scene(original, 140U, nullptr);
    CHECK(base.rgb565.front() == red && base.rgb565.back() == green);

    SyntheticVisuals visuals;
    const render::VisualId id{140U, sha256_hex(original)};
    const auto draw = [&](const std::vector<std::byte> &bytes) {
        return app::decode_frontend_scene(bytes, 140U, &visuals);
    };

    // Nothing generated yet: original pixels.
    CHECK(draw(original).rgb565 == base.rgb565);

    // Pictures of any density fill the same 640x480 area.
    for (const int density : {1, 2, 3, 5}) {
        visuals.density = density;
        visuals.generate(id, {640, 480});
        const auto shown = draw(original);
        CHECK(shown.width == 640U && shown.height == 480U && shown.rgb565.size() == 640U * 480U);
        CHECK(shown.rgb565[319] == blue && shown.rgb565[320] == red);
        CHECK(shown.rgb565[479 * 640 + 319] == blue && shown.rgb565[479 * 640 + 320] == red);
    }

    // The window's size is a separate matter: it neither asks for other
    // pictures nor moves the pointer mapping.
    const auto generated = visuals.cache.size();
    for (const render::Extent window : {render::Extent{640, 480}, {1920, 1080}, {2880, 2160}}) {
        const auto place = render::place_picture({640, 480}, window, render::ScalePolicy::fit);
        CHECK(place.width * 480 == place.height * 640);
        CHECK(draw(original).rgb565[320] == red);
    }
    CHECK(visuals.cache.size() == generated);

    // Damaged pixels, a truncated picture and another shape: original pixels.
    visuals.density = 2;
    auto &entry = visuals.cache.at(visuals.key(id, {1280, 960}));
    const auto good = entry;
    entry.visual.image.rgb565[7] ^= 1U;
    CHECK(draw(original).rgb565 == base.rgb565);
    entry.visual.image.rgb565.pop_back();
    entry.pixels_sha256 = SyntheticVisuals::digest(entry.visual.image.rgb565);
    CHECK(draw(original).rgb565 == base.rgb565);
    entry = good;
    entry.visual.image.size = {1920, 640};
    CHECK(draw(original).rgb565 == base.rgb565);
    entry = good;
    CHECK(draw(original).rgb565 != base.rgb565);

    // Another recipe, or another base, does not match what was generated.
    visuals.recipe = "stripes 2 strength=3";
    CHECK(draw(original).rgb565 == base.rgb565);
    visuals.recipe = "stripes 1 strength=3";
    const auto other = scene(true);
    CHECK(draw(other).rgb565.front() == green);

    // A provider that answers with a picture of other bytes is not believed.
    entry.visual.source.base_sha256 = sha256_hex(other);
    CHECK(draw(original).rgb565 == base.rgb565);

    // Removing every derivative leaves the original, which was never written.
    visuals.cache.clear();
    CHECK(draw(original).rgb565 == base.rgb565);
    CHECK(original == before);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

#pragma once

#include "mcr/hd/art_file.hpp"
#include "mcr/hd/lighting.hpp"
#include "mcr/render/gl_api.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::hd {

using Point = std::array<double, 2>; // in game pixels
using Color = std::array<float, 4>;

struct Box {
    double x{}, y{}, width{}, height{};
};

// A picture in texture memory with its place around the anchor in game pixels.
struct Image {
    GLuint id{};
    int width{}, height{}; // of the texture
    float x{}, y{}, w{}, h{};
    bool enhanced{}; // more texels than the original art, with smaller levels
    bool smooth{};   // already at the size it is shown: offscreen pictures, noise
};

struct ImageData {
    PixelFormat format{};
    int width{}, height{}, levels{1};
    std::span<const std::byte> bytes;
    bool repeats{};
};

struct Vertex {
    float pos[2], uv[2], color[4], map[2], extra[2];
    float world[3]{};
    float normal[3]{};
};

enum class Paint : int {
    ground,  // opaque course art
    sprite,  // premultiplied picture times colour
    solid,   // smooth-edged quad: shadows and skid marks
    smoke,   // noise ribbon
    face,    // lit car or part face, darker on shaded ground unless open
    letters, // coverage in red, sharpened when enlarged
    disc,    // shaded minimap marker
    plain,   // premultiplied colour
    route,   // course preview line, moment and direction in `extra`
    part,    // sprite that reads only `map` to `extra` of its picture
    blur,    // soft enlargement of a tiny picture
    glow     // additive headlight lens / beam halo, clipped by course mask
};

// Which level of the course hides a pixel: 0 is never hidden.
enum class Layer : int { open = 0, ground = 1, bridge = 2 };

// Draws two-dimensional pictures into any framebuffer at any scale. Positions
// are game pixels, so one scene serves the original 640x480 picture and every
// larger output. The context it was created in must be current.
class Painter {
  public:
    Painter();
    ~Painter();
    Painter(const Painter &) = delete;
    Painter &operator=(const Painter &) = delete;

    struct Target {
        GLuint framebuffer{};
        int width{}, height{}; // pixels
    };
    // One rectangle of a target showing one rectangle of the game world.
    struct View {
        Target target;
        int x{}, y{}, width{}, height{}; // pixels, from the left top corner
        Box shown;
        bool hard{};     // original pixel grid: whole pixels and one-bit edges
        bool filtered{}; // better sampling of enlarged and slanted art
        [[nodiscard]] double scale() const noexcept { return height / shown.height; }
    };

    // Takes over the GL state that drawing needs, and gives it back.
    void begin();
    void end();
    void view(const View &view);
    [[nodiscard]] const View &view() const noexcept { return view_; }
    void clear(Color color);
    // The course whose layers hide what is drawn, in absolute course pixels.
    void mask(const Image *mask);
    // Optional dynamic lighting UBO and companion 3D surface G-buffer textures.
    void lighting(const GpuLightingBlock &block);
    void gbuffer(const Image *geom, const Image *albedo);

    void draw(Paint paint, const Image *image, std::span<const Vertex> triangles,
              Layer layer = Layer::open);
    void quad(Paint paint, const Image *image, const std::array<Vertex, 4> &corners,
              Layer layer = Layer::open);
    // `source` is a part of the picture from 0 to 1.
    void rectangle(Paint paint, const Image *image, Box to, Color color = {1, 1, 1, 1},
                   Layer layer = Layer::open, Box source = {0, 0, 1, 1});
    // Multiplies what is there and adds a colour, like the menu panels.
    void modulate(Box area, std::array<float, 3> factor, std::array<float, 3> add);
    [[nodiscard]] Vertex corner(Point at, float u, float v, Color color, float extra0 = 0,
                                float extra1 = 0) const noexcept;
    void flush();

    [[nodiscard]] Image upload(const ImageData &data);
    static void release(Image &image) noexcept;
    [[nodiscard]] const Image &white() const noexcept { return white_; }
    [[nodiscard]] int largest_texture() const noexcept { return largest_; }

    // An offscreen picture, optionally with smooth edges. `finish` makes the
    // result readable as `image`, whose first row is the bottom one.
    struct Surface {
        GLuint framebuffer{}, smooth_framebuffer{}, renderbuffer{};
        Image image;
        int samples{1};
    };
    void resize(Surface &surface, int width, int height, int samples);
    [[nodiscard]] Target target(const Surface &surface) const noexcept;
    // Only the left top `width` x `height` pixels when given.
    void finish(Surface &surface, int width = 0, int height = 0);
    static void release(Surface &surface) noexcept;

  private:
    struct Batch {
        Paint paint{};
        GLuint texture{};
        int filter{};
        Layer layer{};
        friend bool operator==(const Batch &, const Batch &) = default;
    };
    [[nodiscard]] int filter_for(Paint paint, const Image *image) const noexcept;

    GLuint program_{}, arrays_{}, buffer_{}, light_ubo_{};
    GLint u_view_{}, u_mask_rect_{}, u_mode_{}, u_filter_{}, u_layer_{}, u_soft_{};
    Image white_, mask_, gbuf_geom_, gbuf_albedo_;
    View view_{};
    Batch batch_{};
    std::vector<Vertex> vertices_;
    std::array<float, 4> clear_before_{};
    bool bc7_{};
    int largest_{}, smooth_samples_{1};
};

} // namespace mcr::hd

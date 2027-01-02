// Turns a scene into the picture of a course.
#pragma once

#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace studio {

// Linear colours with what later steps need to know about each pixel.
struct Picture {
    int width{}, height{};
    std::vector<V> color; // finished light, before display values
    std::vector<V> normal; // of the first surface
    std::vector<V> albedo; // unlit surface colour for dynamic lighting G-buffer
    std::vector<V> place;  // 3D world position of the first surface
    std::vector<float> spec; // surface specularity/glossiness (0..1)
    std::vector<float> depth; // along the view, 1e9 where nothing is
    std::vector<std::uint16_t> object, material;
    [[nodiscard]] std::size_t at(int x, int y) const {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
               static_cast<std::size_t>(x);
    }
};

struct RenderSettings {
    int samples{16};
    float scale{1}; // pixels per game pixel
    int top{};      // of this strip in the whole picture, in pixels of the output
    std::function<bool(int x, int y)> wanted; // in 16-pixel blocks of the output
};

struct Rgb8 {
    int width{}, height{};
    std::vector<std::uint8_t> rgb;
    [[nodiscard]] V at(int x, int y) const {
        const auto i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                        static_cast<std::size_t>(x)) *
                       3;
        return {rgb[i] / 255.F, rgb[i + 1] / 255.F, rgb[i + 2] / 255.F};
    }
};

// What a ray meets first when thin things do not count.
struct Solid {
    V place, normal;
    float depth{1e9F};
};
Solid behind_thin(const Scene &scene, const Tracer &tracer, const Ray &ray);

Picture render(const Scene &scene, const Tracer &tracer, const Camera &camera, int width,
               int height, const RenderSettings &settings);
// The finished light of a picture that is too large to render at once. Only
// `color` is there.
Picture render_strips(const Scene &scene, const Tracer &tracer, const Camera &camera, int width,
                      int height, const RenderSettings &settings);
// Exposure, tone curve, glow around bright things, and display values.
Rgb8 develop(const Scene &scene, const Picture &picture, float scale = 1);

void write_ppm(const std::string &path, const Rgb8 &image);
Rgb8 shrink(const Rgb8 &image, int width, int height);

} // namespace studio

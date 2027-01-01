// What a picture is made of: shapes, how they look, light, and the camera of
// the game.
#pragma once

#include "mesh.hpp"
#include "tracer.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace studio {

// The race camera: a parallel projection that never turns. A world place lands
// at (x + y) * across, and lower on the picture the nearer and lower it is.
struct Camera {
    static constexpr float across = 199.12127F, down = 68.10348F, up = 264.61744F;
    P2 origin; // added to every place, so that the picture starts near (0, 0)
    [[nodiscard]] P2 pixel(V p) const {
        return {across * (p.x + p.y) + origin.x, origin.y - down * (p.y - p.x) - up * p.z};
    }
    // Away from the viewer.
    [[nodiscard]] static V direction() { return {-.664463F, .664463F, -.342020F}; }
    [[nodiscard]] V on_ground(P2 pixel, float z = 0.F) const {
        const float sum = (pixel.x - origin.x) / across,
                    difference = (origin.y - pixel.y - up * z) / down;
        return {(sum - difference) / 2, (sum + difference) / 2, z};
    }
    [[nodiscard]] Ray ray(P2 pixel) const {
        return {on_ground(pixel) - direction() * 120.F, direction()};
    }
};

struct Hit {
    V p, n, g, t; // place, smooth normal, flat normal, texture place
    V view; // towards the viewer
    int object{};
};
// How a surface looks at one place.
struct Look {
    V color{.5F, .5F, .5F};
    V glow{};
    float mirror{}; // part that is reflected
    float rough{}; // blurs the reflection
    float shine{}; // a soft highlight of the sun
    float shine_size{40};
    V through{}; // part of the light that passes, for glass and water
    V n{}; // starts as the smooth normal
};
using Paint = std::function<void(const Hit &, Look &)>;
struct Material {
    Paint paint;
    std::function<bool(V p, V t)> hole; // true where the surface is missing
    bool glass{}; // light passes on its way to other things
    bool ghost{}; // casts no shadow at all, for painted lines
    // A pole or a wire. The height map for the headlights leaves it out: there it would
    // stand as a wall on everything that it covers in the picture.
    bool thin{};
};

struct Light {
    V p, color;
    float reach{4}; // no light beyond
    float size{.05F}; // softness of the shadows
    V aim{}; // with a length: a cone in this direction
    float cone{-1}; // cosine where it ends
};

struct Sky {
    V sun{unit({.62F, .50F, .78F})}; // towards the sun
    V sun_color{2.6F, 2.4F, 2.05F};
    float sun_size{.02F};
    std::function<V(V direction)> glow = [](V d) {
        return mix(V{.62F, .70F, .80F}, V{.26F, .44F, .80F}, clamp01(d.z * 1.4F));
    };
};

struct DynamicLightExtra {
    V position{};
    V color{1, 1, 1};
    float intensity{1.F};
    float range{4.F};
    V direction{0, 0, -1};
    float inner_cone_deg{28.F};
    float outer_cone_deg{52.F};
    bool spot{};
    bool affects_ground{};
    bool affects_vehicles{true};
    int layer{-1};
    float pulse_hz{};
    float pulse_depth{};
    std::string tag;
};

struct DynamicLighting {
    bool enabled{};
    bool headlights{true};
    V ambient{.14F, .18F, .28F};
    V shade_ambient{.05F, .07F, .13F};
    V sky_color{.20F, .24F, .36F};
    float vehicle_exposure{1.05F};
    float ground_dynamic_scale{1.15F};
    // The scene's own light is for driving without this lighting. With it, ground
    // outside the lamp pools is shown at this share of that brightness.
    float ground_exposure{1.F};
    float specular_strength{1.0F};
    float headlight_scale{1.0F};
    float env_vehicle_scale{1.55F};
    std::vector<DynamicLightExtra> extra;
};

struct Scene {
    Mesh mesh;
    std::vector<Material> materials;
    std::vector<Light> lights;
    Sky sky;
    DynamicLighting dynamic_lighting;
    float exposure{1};
    float saturation{1.08F}, contrast{1.06F};
    float bounce_scale{1.F}; // < 1 deepens shadows for crisper outdoor/night contrast
    float bloom{}, bloom_from{1.1F};
    // Mist and the like: the colour of a place after the air before it.
    std::function<V(V p, V color)> air;
    // What lies behind everything, per pixel of the picture.
    std::function<V(P2 pixel, const Camera &)> backdrop;

    int add(Paint paint) {
        materials.push_back({std::move(paint), {}, false, false});
        return static_cast<int>(materials.size() - 1);
    }
    int add(V color) {
        return add([color](const Hit &, Look &l) { l.color = color; });
    }
    Material &material(int index) { return materials[static_cast<std::size_t>(index)]; }
};

// Bends the normal of `look` by a height field over places.
template <typename Height>
void bump(Look &look, V p, float step, float strength, const Height &height) {
    const float here = height(p);
    const V slope{(height(p + V{step, 0, 0}) - here) / step,
                  (height(p + V{0, step, 0}) - here) / step,
                  (height(p + V{0, 0, step}) - here) / step};
    look.n = unit(look.n - (slope - look.n * dot(slope, look.n)) * strength);
}

} // namespace studio

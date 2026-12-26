// Scene geometry: triangles with a material, smooth normals and texture places.
#pragma once

#include "core.hpp"

namespace studio {

// A place and a turn. Columns are the local axes.
struct Frame {
    V o{}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    [[nodiscard]] V at(V p) const { return o + x * p.x + y * p.y + z * p.z; }
    [[nodiscard]] V dir(V d) const { return x * d.x + y * d.y + z * d.z; }
    [[nodiscard]] Frame operator*(const Frame &f) const {
        return {at(f.o), dir(f.x), dir(f.y), dir(f.z)};
    }
    [[nodiscard]] Frame moved(V d) const { return {at(d), x, y, z}; }
    [[nodiscard]] Frame sized(float k) const { return {o, x * k, y * k, z * k}; }
    [[nodiscard]] Frame sized(V k) const { return {o, x * k.x, y * k.y, z * k.z}; }
    [[nodiscard]] Frame turned(float angle) const { // around the local z axis
        const float c = std::cos(angle), s = std::sin(angle);
        return {o, x * c + y * s, y * c - x * s, z};
    }
    [[nodiscard]] Frame pitched(float angle) const { // around the local y axis, nose up
        const float c = std::cos(angle), s = std::sin(angle);
        return {o, x * c + z * s, y, z * c - x * s};
    }
    [[nodiscard]] Frame rolled(float angle) const { // around the local x axis
        const float c = std::cos(angle), s = std::sin(angle);
        return {o, x, y * c + z * s, z * c - y * s};
    }
};
inline Frame place(V o, float yaw = 0.F, float scale = 1.F) {
    return Frame{o}.turned(yaw).sized(scale);
}
inline Frame place(P2 o, float z = 0.F, float yaw = 0.F, float scale = 1.F) {
    return place(lift(o, z), yaw, scale);
}
// A frame whose local z axis runs along `axis`.
Frame along(V o, V axis);

struct Vertex {
    V p, n, t; // place, normal, texture place
};
struct Triangle {
    std::uint32_t a, b, c;
    std::uint16_t material;
    std::uint16_t object; // for variation and outlines
};

class Mesh {
  public:
    std::vector<Vertex> vertices;
    std::vector<Triangle> triangles;

    // What the following shapes are made of.
    Mesh &use(int material) {
        material_ = static_cast<std::uint16_t>(material);
        ++object_;
        return *this;
    }
    [[nodiscard]] int material() const { return material_; }

    std::uint32_t vertex(V p, V n, V t) {
        vertices.push_back({p, n, t});
        return static_cast<std::uint32_t>(vertices.size() - 1);
    }
    void face(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        triangles.push_back({a, b, c, material_, object_});
    }
    void quad(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
        face(a, b, c), face(a, c, d);
    }
    // Flat pieces. The normal follows from the counterclockwise order.
    void flat(std::span<const V> corners, std::span<const V> texture = {});
    void flat(std::initializer_list<V> corners) {
        flat(std::span(corners.begin(), corners.size()));
    }

    // Solids. Texture places are in the local units of the frame.
    void box(const Frame &f, V low, V high);
    void box(const Frame &f, V size) {
        box(f, {-size.x / 2, -size.y / 2, 0}, {size.x / 2, size.y / 2, size.z});
    }
    // A box with bevelled edges, which catches light like a real object.
    void block(const Frame &f, V size, float bevel);
    // A closed profile of (radius, z) points turned around the z axis.
    void lathe(const Frame &f, std::span<const P2> profile, int sides, bool smooth = true,
               float from = 0.F, float to = 2 * pi);
    void lathe(const Frame &f, std::initializer_list<P2> profile, int sides, bool smooth = true) {
        lathe(f, std::span(profile.begin(), profile.size()), sides, smooth);
    }
    void cylinder(const Frame &f, float radius, float height, int sides = 20, float top = -1.F);
    void ball(const Frame &f, float radius, int sides = 20);
    void torus(const Frame &f, float radius, float tube, int sides = 32, int round = 10,
               float from = 0.F, float to = 2 * pi);
    // A bar between two points.
    void rod(V a, V b, float radius, int sides = 6, float end = -1.F);
    void beam(V a, V b, float width, float height); // square section, upright
    // A tube through points.
    void tube(std::span<const V> points, std::span<const float> radii, int sides,
              bool closed = false);
    void tube(std::span<const V> points, float radius, int sides, bool closed = false) {
        const std::vector<float> radii(points.size(), radius);
        tube(points, radii, sides, closed);
    }
    // An outline in the xy plane of the frame, raised by `height`. Any simple
    // polygon, counterclockwise or not. With a bevel the top edge is rounded.
    void prism(const Frame &f, std::span<const P2> outline, float height, float bevel = 0.F);
    void prism(const Frame &f, std::initializer_list<P2> outline, float height, float bevel = 0.F) {
        prism(f, std::span(outline.begin(), outline.size()), height, bevel);
    }
    // A sheet z = height(x, y) over a grid of `nx` by `ny` cells.
    void sheet(P2 low, P2 high, int nx, int ny, const std::function<float(float, float)> &height,
               const std::function<bool(float, float)> &keep = {});
    // A ball pushed in and out along its normals, for rocks and bushes.
    void blob(const Frame &f, float radius, int detail, const std::function<float(V)> &offset);

    // Another mesh, placed. Materials stay as they are.
    void add(const Mesh &other, const Frame &f);

  private:
    std::uint16_t material_{}, object_{};
};

// Ear clipping: indices into `outline`, three for every triangle, counterclockwise.
std::vector<int> triangulate(std::span<const P2> outline);

std::vector<P2> rounded_box(P2 half, float radius, int steps = 5);
std::vector<P2> regular(int corners, float radius, float turn = 0.F);

} // namespace studio

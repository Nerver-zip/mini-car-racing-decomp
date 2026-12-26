// Finds what a ray meets first: a four-way tree of boxes over all triangles.
#pragma once

#include "mesh.hpp"

#include <functional>
#include <limits>

namespace studio {

struct Ray {
    V o, d;
};

struct Strike {
    float distance{std::numeric_limits<float>::infinity()};
    std::uint32_t triangle{~0U};
    float u{}, v{};
    [[nodiscard]] bool any() const { return triangle != ~0U; }
};

class Tracer {
  public:
    // Decides whether a triangle counts at a place, for cut-out pictures and glass.
    using Accept = std::function<bool(std::uint32_t triangle, float u, float v)>;

    explicit Tracer(const Mesh &mesh);
    // `special` marks triangles that ask `accept`.
    void set_special(std::vector<std::uint8_t> special) { special_ = std::move(special); }

    [[nodiscard]] Strike first(const Ray &ray, float from, float to,
                               const Accept *accept = nullptr) const;
    [[nodiscard]] bool blocked(const Ray &ray, float from, float to,
                               const Accept *accept = nullptr) const;

  private:
    struct alignas(16) Node {
        float low[3][4], high[3][4];
        std::int32_t child[4]; // node, or ~first triangle of a leaf
        std::int32_t count[4]; // triangles in a leaf, -1 for an empty place
    };
    struct Face {
        V a, ab, ac;
        std::uint32_t id;
    };
    template <bool Any>
    [[nodiscard]] Strike walk(const Ray &ray, float from, float to, const Accept *accept) const;

    std::vector<Node> nodes_;
    std::vector<Face> faces_;
    std::vector<std::uint8_t> special_;
    bool empty_{};
};

} // namespace studio

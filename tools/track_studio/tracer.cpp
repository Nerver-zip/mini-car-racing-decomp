#include "tracer.hpp"

#include <atomic>
#include <cstring>
#include <deque>
#include <emmintrin.h>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>

namespace studio {
namespace {

struct Box {
    V low{1e30F, 1e30F, 1e30F}, high{-1e30F, -1e30F, -1e30F};
    void grow(V p) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    void grow(const Box &b) { // which may be empty
        low = {std::min(low.x, b.low.x), std::min(low.y, b.low.y), std::min(low.z, b.low.z)};
        high = {std::max(high.x, b.high.x), std::max(high.y, b.high.y), std::max(high.z, b.high.z)};
    }
    [[nodiscard]] float area() const {
        const V d = high - low;
        return d.x < 0 ? 0.F : d.x * d.y + d.y * d.z + d.z * d.x;
    }
};
float axis_of(V v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

// Two-way tree, built first and then folded into the four-way one.
struct Pair {
    Box box;
    std::unique_ptr<Pair> left, right;
    std::uint32_t first{}, count{};
};

struct Builder {
    std::vector<Box> boxes;
    std::vector<V> centres;
    std::vector<std::uint32_t> order;

    std::unique_ptr<Pair> build(std::uint32_t first, std::uint32_t count, int depth) {
        auto node = std::make_unique<Pair>();
        Box middle;
        for (auto i = first; i < first + count; ++i)
            node->box.grow(boxes[order[i]]), middle.grow(centres[order[i]]);
        node->first = first, node->count = count;
        if (count <= 2) return node;
        constexpr int bins = 16;
        float best = static_cast<float>(count) * node->box.area();
        int best_axis = -1, best_bin = 0;
        for (int axis = 0; axis < 3; ++axis) {
            const float low = axis_of(middle.low, axis), size = axis_of(middle.high, axis) - low;
            if (size < 1e-9F) continue;
            std::array<Box, bins> box;
            std::array<std::uint32_t, bins> many{};
            const float scale = bins / size * .9999F;
            for (auto i = first; i < first + count; ++i) {
                const auto b =
                    static_cast<std::size_t>((axis_of(centres[order[i]], axis) - low) * scale);
                box[b].grow(boxes[order[i]]), ++many[b];
            }
            std::array<float, bins> right{};
            Box sum;
            std::uint32_t total = 0;
            for (std::size_t b = bins - 1; b > 0; --b) {
                sum.grow(box[b]), total += many[b];
                right[b] = sum.area() * static_cast<float>(total);
            }
            sum = {}, total = 0;
            for (std::size_t b = 0; b + 1 < bins; ++b) {
                sum.grow(box[b]), total += many[b];
                const float cost =
                    sum.area() * static_cast<float>(total) + right[b + 1] + node->box.area() * .7F;
                if (total && total < count && cost < best)
                    best = cost, best_axis = axis, best_bin = static_cast<int>(b);
            }
        }
        std::uint32_t split = first + count / 2;
        if (best_axis >= 0) {
            const float low = axis_of(middle.low, best_axis);
            const float scale = bins / (axis_of(middle.high, best_axis) - low) * .9999F;
            const auto cut = std::partition(
                order.begin() + first, order.begin() + first + count, [&](std::uint32_t t) {
                    return static_cast<int>((axis_of(centres[t], best_axis) - low) * scale) <=
                           best_bin;
                });
            split = static_cast<std::uint32_t>(cut - order.begin());
        } else if (count <= 4) {
            return node;
        }
        if (depth < 5) {
            auto left = std::async(std::launch::async,
                                   [&] { return build(first, split - first, depth + 1); });
            node->right = build(split, first + count - split, depth + 1);
            node->left = left.get();
        } else {
            node->left = build(first, split - first, depth + 1);
            node->right = build(split, first + count - split, depth + 1);
        }
        return node;
    }
};

} // namespace

Tracer::Tracer(const Mesh &mesh) {
    const auto count = mesh.triangles.size();
    empty_ = count == 0;
    if (empty_) return;
    Builder builder;
    builder.boxes.resize(count), builder.centres.resize(count), builder.order.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto &t = mesh.triangles[i];
        for (const auto v : {t.a, t.b, t.c}) {
            const V p = mesh.vertices[v].p;
            if (!(std::abs(p.x) < 1e4F && std::abs(p.y) < 1e4F &&
                  std::abs(p.z) < 1e4F)) // also when it is no number
                throw std::runtime_error("a shape of material " + std::to_string(t.material) +
                                         " has a corner nowhere");
            builder.boxes[i].grow(p);
        }
        builder.centres[i] = (builder.boxes[i].low + builder.boxes[i].high) * .5F;
        builder.order[i] = static_cast<std::uint32_t>(i);
    }
    const auto root = builder.build(0, static_cast<std::uint32_t>(count), 0);
    faces_.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto &t = mesh.triangles[builder.order[i]];
        const V a = mesh.vertices[t.a].p;
        faces_[i] = {a, mesh.vertices[t.b].p - a, mesh.vertices[t.c].p - a, builder.order[i]};
    }
    nodes_.reserve(count / 2 + 1);
    const std::function<std::int32_t(const Pair &)> fold = [&](const Pair &pair) {
        std::array<const Pair *, 4> child{&pair};
        std::size_t many = 1;
        while (many < 4) { // open the largest box
            std::size_t pick = 4;
            for (std::size_t i = 0; i < many; ++i)
                if (child[i]->left && (pick == 4 || child[i]->box.area() > child[pick]->box.area()))
                    pick = i;
            if (pick == 4) break;
            const Pair *open = child[pick];
            child[pick] = open->left.get(), child[many++] = open->right.get();
        }
        const auto index = nodes_.size();
        nodes_.emplace_back();
        for (std::size_t i = 0; i < 4; ++i) {
            const Box box = i < many ? child[i]->box : Box{};
            const std::int32_t link = i >= many ? 0
                                      : child[i]->left
                                          ? fold(*child[i])
                                          : ~static_cast<std::int32_t>(child[i]->first);
            auto &node = nodes_[index];
            for (int a = 0; a < 3; ++a)
                node.low[a][i] = axis_of(box.low, a), node.high[a][i] = axis_of(box.high, a);
            node.child[i] = link;
            node.count[i] = i >= many        ? -1
                            : child[i]->left ? 0
                                             : static_cast<std::int32_t>(child[i]->count);
        }
        return static_cast<std::int32_t>(index);
    };
    (void)fold(*root);
}

template <bool Any>
Strike Tracer::walk(const Ray &ray, float from, float to, const Accept *accept) const {
    Strike best;
    best.distance = to;
    if (empty_) return best;
    const auto invert = [](float d) {
        return 1.F / (std::abs(d) < 1e-20F ? std::copysign(1e-20F, d) : d);
    };
    const std::array<float, 3> o{ray.o.x, ray.o.y, ray.o.z},
        inv{invert(ray.d.x), invert(ray.d.y), invert(ray.d.z)};
    __m128 origin[3], inverse[3];
    for (std::size_t a = 0; a < 3; ++a)
        origin[a] = _mm_set1_ps(o[a]), inverse[a] = _mm_set1_ps(inv[a]);
    std::array<std::int32_t, 160> stack;
    std::array<float, 160> reach;
    int depth = 0;
    stack[0] = 0, reach[0] = from, depth = 1;
    while (depth) {
        --depth;
        if (reach[static_cast<std::size_t>(depth)] > best.distance) continue;
        const Node &node = nodes_[static_cast<std::size_t>(stack[static_cast<std::size_t>(depth)])];
        __m128 enter = _mm_set1_ps(from), leave = _mm_set1_ps(best.distance);
        for (int a = 0; a < 3; ++a) {
            const __m128 l =
                _mm_mul_ps(_mm_sub_ps(_mm_load_ps(node.low[a]), origin[a]), inverse[a]);
            const __m128 h =
                _mm_mul_ps(_mm_sub_ps(_mm_load_ps(node.high[a]), origin[a]), inverse[a]);
            enter = _mm_max_ps(enter, _mm_min_ps(l, h)),
            leave = _mm_min_ps(leave, _mm_max_ps(l, h));
        }
        const int mask = _mm_movemask_ps(_mm_cmple_ps(enter, leave));
        if (!mask) continue;
        alignas(16) float near[4];
        _mm_store_ps(near, enter);
        std::array<int, 4> open{};
        int many = 0;
        for (int i = 0; i < 4; ++i) {
            if (!(mask >> i & 1) || node.count[i] < 0) continue;
            if (node.count[i] == 0) {
                int at = many++;
                for (; at > 0 && near[open[static_cast<std::size_t>(at - 1)]] < near[i]; --at)
                    open[static_cast<std::size_t>(at)] = open[static_cast<std::size_t>(at - 1)];
                open[static_cast<std::size_t>(at)] = i;
                continue;
            }
            const auto first = static_cast<std::size_t>(~node.child[i]);
            for (std::size_t j = first; j < first + static_cast<std::size_t>(node.count[i]); ++j) {
                const Face &f = faces_[j];
                const V p = cross(ray.d, f.ac);
                const float det = dot(f.ab, p);
                if (std::abs(det) < 1e-14F) continue;
                const float scale = 1.F / det;
                const V s = ray.o - f.a;
                const float u = dot(s, p) * scale;
                if (u < 0.F || u > 1.F) continue;
                const V q = cross(s, f.ab);
                const float v = dot(ray.d, q) * scale;
                if (v < 0.F || u + v > 1.F) continue;
                const float t = dot(f.ac, q) * scale;
                if (t <= from || t >= best.distance) continue;
                if (accept && !special_.empty() && special_[f.id] && !(*accept)(f.id, u, v))
                    continue;
                best = {t, f.id, u, v};
                if constexpr (Any) return best;
            }
        }
        for (int i = 0; i < many; ++i) {
            const int c = open[static_cast<std::size_t>(i)];
            stack[static_cast<std::size_t>(depth)] = node.child[c];
            reach[static_cast<std::size_t>(depth++)] = near[c];
        }
    }
    return best;
}

Strike Tracer::first(const Ray &ray, float from, float to, const Accept *accept) const {
    return walk<false>(ray, from, to, accept);
}
bool Tracer::blocked(const Ray &ray, float from, float to, const Accept *accept) const {
    return walk<true>(ray, from, to, accept).any();
}

} // namespace studio

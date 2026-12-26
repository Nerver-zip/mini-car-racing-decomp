#include "mesh.hpp"

#include <atomic>
#include <map>
#include <thread>

namespace studio {

void parallel(int count, const std::function<void(int)> &work) {
    const unsigned many = std::max(1U, std::thread::hardware_concurrency());
    std::atomic<int> next{0};
    std::vector<std::thread> threads;
    for (unsigned i = 0; i < many; ++i)
        threads.emplace_back([&] {
            for (int at = next++; at < count; at = next++) work(at);
        });
    for (auto &t : threads) t.join();
}

Frame along(V o, V axis) {
    const V z = unit(axis);
    const V x = unit(std::abs(z.z) > .95F ? cross(V{0, 1, 0}, z) : cross(V{0, 0, 1}, z));
    return {o, x, cross(z, x), z};
}

void Mesh::flat(std::span<const V> corners, std::span<const V> texture) {
    V n{};
    for (std::size_t i = 1; i + 1 < corners.size(); ++i)
        n += cross(corners[i] - corners[0], corners[i + 1] - corners[0]);
    n = unit(n);
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (std::size_t i = 0; i < corners.size(); ++i)
        vertex(corners[i], n, texture.empty() ? corners[i] : texture[i]);
    for (std::uint32_t i = 1; i + 1 < corners.size(); ++i) face(first, first + i, first + i + 1);
}

void Mesh::box(const Frame &f, V a, V b) {
    const std::array<V, 8> c{V{a.x, a.y, a.z}, V{b.x, a.y, a.z}, V{b.x, b.y, a.z},
                             V{a.x, b.y, a.z}, V{a.x, a.y, b.z}, V{b.x, a.y, b.z},
                             V{b.x, b.y, b.z}, V{a.x, b.y, b.z}};
    constexpr std::array<std::array<int, 4>, 6> sides{
        {{0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}, {4, 5, 6, 7}, {3, 2, 1, 0}}};
    for (const auto &s : sides) {
        std::array<V, 4> p, t;
        for (std::size_t i = 0; i < 4; ++i)
            t[i] = c[static_cast<std::size_t>(s[i])], p[i] = f.at(t[i]);
        flat(p, t);
    }
}

void Mesh::block(const Frame &f, V size, float bevel) {
    prism(f, rounded_box({size.x / 2, size.y / 2}, bevel, 2), size.z, bevel);
}

void Mesh::lathe(const Frame &f, std::span<const P2> profile, int sides, bool smooth, float from,
                 float to) {
    const bool whole = to - from > 2 * pi - 1e-4F;
    for (std::size_t i = 0; i + 1 < profile.size(); ++i) {
        const P2 a = profile[i], b = profile[i + 1];
        const P2 side = unit(b - a);
        // Rounded where the profile bends by less than about 35 degrees.
        const auto blend = [&](std::size_t j, std::size_t k) {
            if (!smooth || j >= profile.size() || k >= profile.size()) return side;
            const P2 other = unit(profile[k] - profile[j]);
            return dot(other, side) > .8F ? unit(other + side) : side;
        };
        const P2 na = i > 0 ? blend(i - 1, i) : side, nb = blend(i + 1, i + 2);
        const auto first = static_cast<std::uint32_t>(vertices.size());
        for (int s = 0; s <= sides; ++s) {
            const float angle = mix(from, to, static_cast<float>(s) / static_cast<float>(sides));
            const float c = std::cos(angle), sn = std::sin(angle);
            const auto put = [&](P2 p, P2 d) {
                const V local{p.x * c, p.x * sn, p.y};
                vertex(f.at(local), unit(f.dir({d.y * c, d.y * sn, -d.x})), local);
            };
            put(a, na), put(b, nb);
        }
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(sides); ++s) {
            const auto v = first + 2 * s;
            if (a.x > 1e-6F) face(v, v + 2, v + 1);
            if (b.x > 1e-6F) face(v + 1, v + 2, v + 3);
        }
    }
    (void)whole;
}

void Mesh::cylinder(const Frame &f, float radius, float height, int sides, float top) {
    if (top < 0) top = radius;
    lathe(f, {{0, 0}, {radius, 0}, {top, height}, {0, height}}, sides);
}

void Mesh::ball(const Frame &f, float radius, int sides) {
    const int rings = std::max(4, sides / 2);
    std::vector<P2> profile;
    for (int i = 0; i <= rings; ++i) {
        const float a = pi * static_cast<float>(i) / static_cast<float>(rings);
        profile.push_back({std::max(0.F, std::sin(a) * radius), -std::cos(a) * radius});
    }
    lathe(f, profile, sides);
}

void Mesh::torus(const Frame &f, float radius, float tube, int sides, int round, float from,
                 float to) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (int i = 0; i <= sides; ++i) {
        const float a = mix(from, to, static_cast<float>(i) / static_cast<float>(sides));
        for (int j = 0; j <= round; ++j) {
            const float b = 2 * pi * static_cast<float>(j) / static_cast<float>(round);
            const V n{std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b)};
            const V p{std::cos(a) * radius + n.x * tube, std::sin(a) * radius + n.y * tube,
                      n.z * tube};
            vertex(f.at(p), unit(f.dir(n)), {a * radius, b * tube, 0});
        }
    }
    const auto row = static_cast<std::uint32_t>(round + 1);
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(sides); ++i)
        for (std::uint32_t j = 0; j < static_cast<std::uint32_t>(round); ++j) {
            const auto v = first + i * row + j;
            quad(v, v + row, v + row + 1, v + 1);
        }
}

void Mesh::rod(V a, V b, float radius, int sides, float end) {
    const V axis = b - a;
    cylinder(along(a, axis), radius, length(axis), sides, end);
}

void Mesh::beam(V a, V b, float width, float height) {
    const V axis = b - a;
    const float l = length(axis);
    const V x = unit(axis), side = cross(V{0, 0, 1}, x),
            y = length(side) > 1e-3F ? unit(side) : V{0, 1, 0},
            z = cross(x, y); // upright beams too
    box({a, x, y, z}, {0, -width / 2, -height / 2}, {l, width / 2, height / 2});
}

void Mesh::tube(std::span<const V> points, std::span<const float> radii, int sides, bool closed) {
    const auto count = points.size();
    if (count < 2) return;
    const auto first = static_cast<std::uint32_t>(vertices.size());
    float s = 0;
    V side{};
    const auto rings = count + (closed ? 1 : 0);
    for (std::size_t i = 0; i < rings; ++i) {
        const auto here = i % count;
        const V back = points[closed ? (here + count - 1) % count : (here ? here - 1 : 0)];
        const V next = points[closed ? (here + 1) % count : std::min(here + 1, count - 1)];
        const V axis = unit(next - back);
        // Carry the frame along, so the tube does not twist.
        side = i ? unit(side - axis * dot(side, axis)) : along({}, axis).x;
        const V up = cross(axis, side);
        if (i) s += length(points[here] - points[(i - 1) % count]);
        for (int j = 0; j <= sides; ++j) {
            const float a = 2 * pi * static_cast<float>(j) / static_cast<float>(sides);
            const V n = side * std::cos(a) + up * std::sin(a);
            vertex(points[here] + n * radii[here], n, {s, a * radii[here], 0});
        }
    }
    const auto row = static_cast<std::uint32_t>(sides + 1);
    for (std::uint32_t i = 0; i + 1 < rings; ++i)
        for (std::uint32_t j = 0; j < static_cast<std::uint32_t>(sides); ++j) {
            const auto v = first + i * row + j;
            quad(v, v + 1, v + row + 1, v + row);
        }
    if (closed) return;
    for (const bool last : {false, true}) {
        const V centre = points[last ? count - 1 : 0];
        const V n = unit(last ? centre - points[count - 2] : centre - points[1]);
        const auto base = static_cast<std::uint32_t>(last ? first + (count - 1) * row : first);
        const auto middle = vertex(centre, n, {});
        const auto ring = static_cast<std::uint32_t>(vertices.size());
        for (std::uint32_t j = 0; j < row; ++j) {
            const V p = vertices[base + j].p;
            vertex(p, n, {});
        }
        for (std::uint32_t j = 0; j + 1 < row; ++j)
            last ? face(middle, ring + j, ring + j + 1) : face(middle, ring + j + 1, ring + j);
    }
}

std::vector<int> triangulate(std::span<const P2> outline) {
    std::vector<int> result, left;
    float area = 0;
    const int count = static_cast<int>(outline.size());
    for (int i = 0; i < count; ++i)
        area += cross(outline[static_cast<std::size_t>(i)],
                      outline[static_cast<std::size_t>((i + 1) % count)]);
    for (int i = 0; i < count; ++i) left.push_back(area > 0 ? i : count - 1 - i);
    const auto at = [&](std::size_t i) {
        return outline[static_cast<std::size_t>(left[i % left.size()])];
    };
    int guard = count * count;
    for (std::size_t i = 0; left.size() > 3 && guard-- > 0;) {
        const auto n = left.size();
        i %= n;
        const P2 a = at(i + n - 1), b = at(i), c = at(i + 1);
        bool ear = cross(b - a, c - b) > 1e-12F;
        for (std::size_t j = 2; ear && j + 1 < n; ++j) {
            const P2 p = at(i + j);
            // The ends of a bridge to a hole occur twice in the outline.
            if (length(p - a) < 1e-6F || length(p - b) < 1e-6F || length(p - c) < 1e-6F) continue;
            if (cross(b - a, p - a) > -1e-9F && cross(c - b, p - b) > -1e-9F &&
                cross(a - c, p - c) > -1e-9F)
                ear = false;
        }
        if (!ear) {
            ++i;
            continue;
        }
        for (const auto k : {i + n - 1, i, i + 1}) result.push_back(left[k % n]);
        left.erase(left.begin() + static_cast<std::ptrdiff_t>(i));
        guard = static_cast<int>(left.size() * left.size()) + 8;
    }
    if (left.size() == 3) result.insert(result.end(), left.begin(), left.end());
    return result;
}

void Mesh::prism(const Frame &f, std::span<const P2> given, float height, float bevel) {
    std::vector<P2> outline(given.begin(), given.end());
    float area = 0;
    for (std::size_t i = 0; i < outline.size(); ++i)
        area += cross(outline[i], outline[(i + 1) % outline.size()]);
    if (area < 0) std::reverse(outline.begin(), outline.end());
    const auto n = outline.size();
    std::vector<P2> normal(n), inner(outline);
    for (std::size_t i = 0; i < n; ++i) {
        const P2 a = unit(outline[i] - outline[(i + n - 1) % n]),
                 b = unit(outline[(i + 1) % n] - outline[i]);
        const P2 out = unit(P2{a.y + b.y, -a.x - b.x});
        normal[i] = out;
        const float stretch = 1.F / std::max(.35F, dot(out, P2{a.y, -a.x}));
        if (bevel > 0) inner[i] = outline[i] - out * (bevel * stretch);
    }
    const float wall = std::max(0.F, height - bevel);
    float s = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const auto j = (i + 1) % n;
        const P2 a = outline[i], b = outline[j], d = unit(b - a), out{d.y, -d.x};
        const float l = length(b - a);
        const auto smooth_at = [&](std::size_t k) {
            return dot(normal[k], out) > .8F ? normal[k] : out;
        };
        const P2 na = smooth_at(i), nb = smooth_at(j);
        const auto v = [&](P2 p, float z, V d3, float u) {
            return vertex(f.at(lift(p, z)), unit(f.dir(d3)), {u, z, 0});
        };
        if (wall > 0)
            quad(v(a, 0, lift(na), s), v(b, 0, lift(nb), s + l), v(b, wall, lift(nb), s + l),
                 v(a, wall, lift(na), s));
        if (bevel > 0) {
            const auto a0 = v(a, wall, lift(na, .4F), s), b0 = v(b, wall, lift(nb, .4F), s + l);
            const auto b1 = v(inner[j], height, lift(nb, 1.6F), s + l),
                       a1 = v(inner[i], height, lift(na, 1.6F), s);
            quad(a0, b0, b1, a1);
        }
        s += l;
    }
    const auto faces = triangulate(inner);
    const auto top = static_cast<std::uint32_t>(vertices.size());
    for (const auto p : inner)
        vertex(f.at(lift(p, height)), unit(f.dir({0, 0, 1})), lift(p, height));
    for (std::size_t i = 0; i + 2 < faces.size(); i += 3)
        face(top + static_cast<std::uint32_t>(faces[i]),
             top + static_cast<std::uint32_t>(faces[i + 1]),
             top + static_cast<std::uint32_t>(faces[i + 2]));
}

void Mesh::sheet(P2 low, P2 high, int nx, int ny, const std::function<float(float, float)> &height,
                 const std::function<bool(float, float)> &keep) {
    const auto columns = static_cast<std::size_t>(nx + 1), rows = static_cast<std::size_t>(ny + 1);
    const float dx = (high.x - low.x) / static_cast<float>(nx),
                dy = (high.y - low.y) / static_cast<float>(ny);
    std::vector<float> z(columns * rows);
    parallel(ny + 1, [&](int j) {
        for (int i = 0; i <= nx; ++i)
            z[static_cast<std::size_t>(j) * columns + static_cast<std::size_t>(i)] =
                height(low.x + dx * static_cast<float>(i), low.y + dy * static_cast<float>(j));
    });
    const auto at = [&](int i, int j) {
        return z[static_cast<std::size_t>(std::clamp(j, 0, ny)) * columns +
                 static_cast<std::size_t>(std::clamp(i, 0, nx))];
    };
    const auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.reserve(vertices.size() + columns * rows);
    for (int j = 0; j <= ny; ++j)
        for (int i = 0; i <= nx; ++i) {
            const V p{low.x + dx * static_cast<float>(i), low.y + dy * static_cast<float>(j),
                      at(i, j)};
            const V n = unit({(at(i - 1, j) - at(i + 1, j)) / (2 * dx),
                              (at(i, j - 1) - at(i, j + 1)) / (2 * dy), 1});
            vertex(p, n, p);
        }
    const auto row = static_cast<std::uint32_t>(columns);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            if (keep && !keep(low.x + dx * (static_cast<float>(i) + .5F),
                              low.y + dy * (static_cast<float>(j) + .5F)))
                continue;
            const auto v =
                first + static_cast<std::uint32_t>(j) * row + static_cast<std::uint32_t>(i);
            quad(v, v + 1, v + row + 1, v + row);
        }
}

void Mesh::blob(const Frame &f, float radius, int detail, const std::function<float(V)> &offset) {
    // A subdivided octahedron: even triangles without poles.
    const int n = detail;
    std::map<std::array<int, 3>, std::uint32_t> made;
    std::vector<V> local;
    const auto first = static_cast<std::uint32_t>(vertices.size());
    const auto corner = [&](int x, int y, int z) {
        const auto [found, fresh] =
            made.try_emplace({x, y, z}, static_cast<std::uint32_t>(vertices.size()));
        if (fresh) {
            const V d = unit({static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)});
            const V p = d * (radius * (1.F + offset(d)));
            local.push_back(p);
            vertex(f.at(p), {}, p);
        }
        return found->second;
    };
    const auto start = triangles.size();
    for (int sign = 0; sign < 8; ++sign) {
        const int sx = sign & 1 ? -1 : 1, sy = sign & 2 ? -1 : 1, sz = sign & 4 ? -1 : 1;
        const bool flip = sx * sy * sz < 0;
        const auto put = [&](std::array<int, 3> a, std::array<int, 3> b, std::array<int, 3> c) {
            const auto v = [&](std::array<int, 3> p) {
                return corner(p[0] * sx, p[1] * sy, p[2] * sz);
            };
            const auto va = v(a), vb = v(b), vc = v(c);
            flip ? face(va, vc, vb) : face(va, vb, vc);
        };
        for (int i = 0; i < n; ++i)
            for (int j = 0; i + j < n; ++j) {
                const int k = n - i - j;
                put({i, j, k}, {i + 1, j, k - 1}, {i, j + 1, k - 1});
                if (k >= 2) put({i + 1, j, k - 1}, {i + 1, j + 1, k - 2}, {i, j + 1, k - 1});
            }
    }
    for (std::size_t i = start; i < triangles.size(); ++i) {
        const auto &t = triangles[i];
        const V n3 = cross(vertices[t.b].p - vertices[t.a].p, vertices[t.c].p - vertices[t.a].p);
        for (const auto v : {t.a, t.b, t.c}) vertices[v].n += n3;
    }
    for (auto v = first; v < vertices.size(); ++v) vertices[v].n = unit(vertices[v].n);
}

void Mesh::add(const Mesh &other, const Frame &f) {
    const auto base = static_cast<std::uint32_t>(vertices.size());
    const bool mirrored = dot(cross(f.x, f.y), f.z) < 0;
    // Normals go through the inverse transpose, for frames with uneven sizes.
    const V nx = cross(f.y, f.z), ny = cross(f.z, f.x), nz = cross(f.x, f.y);
    vertices.reserve(vertices.size() + other.vertices.size());
    for (const auto &v : other.vertices) {
        const V n = unit(nx * v.n.x + ny * v.n.y + nz * v.n.z);
        vertices.push_back({f.at(v.p), mirrored ? -n : n, v.t});
    }
    triangles.reserve(triangles.size() + other.triangles.size());
    const auto object = static_cast<std::uint16_t>(object_ + 1);
    std::uint16_t last = object;
    for (auto t : other.triangles) {
        t.a += base, t.b += base, t.c += base;
        t.object = static_cast<std::uint16_t>(t.object + object);
        last = std::max(last, t.object);
        if (mirrored) std::swap(t.b, t.c);
        triangles.push_back(t);
    }
    object_ = last;
}

std::vector<P2> rounded_box(P2 half, float radius, int steps) {
    std::vector<P2> result;
    radius = std::min({radius, half.x, half.y});
    for (int corner = 0; corner < 4; ++corner) {
        const float sx = corner == 0 || corner == 3 ? 1.F : -1.F, sy = corner < 2 ? 1.F : -1.F;
        for (int i = 0; i <= steps; ++i) {
            const float a =
                (static_cast<float>(corner) + static_cast<float>(i) / static_cast<float>(steps)) *
                pi / 2;
            result.push_back({sx * (half.x - radius) + std::cos(a) * radius,
                              sy * (half.y - radius) + std::sin(a) * radius});
        }
    }
    return result;
}

std::vector<P2> regular(int corners, float radius, float turn) {
    std::vector<P2> result;
    for (int i = 0; i < corners; ++i)
        result.push_back(
            polar(turn + 2 * pi * static_cast<float>(i) / static_cast<float>(corners), radius));
    return result;
}

} // namespace studio

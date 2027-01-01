#include "course_file.hpp"

#include "mcr/formats/asphalt_duell_minimap.hpp"

#include <atomic>
#include <bit>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

namespace studio {
namespace {

class Bytes {
  public:
    std::vector<std::byte> data;
    [[nodiscard]] std::size_t size() const { return data.size(); }
    template <typename T> void put(T value) {
        const auto raw = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
        data.insert(data.end(), raw.begin(), raw.end());
    }
    void u32(std::size_t v) { put(static_cast<std::uint32_t>(v)); }
    void f32(float v) { put(v); }
    void vec(V v) { f32(v.x), f32(v.y), f32(v.z); }
    void align(std::byte padding = {}) {
        while (data.size() % 4) data.push_back(padding);
    }
    void set(std::size_t at, std::size_t v) {
        const auto raw = std::bit_cast<std::array<std::byte, 4>>(static_cast<std::uint32_t>(v));
        std::copy(raw.begin(), raw.end(), data.begin() + static_cast<std::ptrdiff_t>(at));
    }
};

// ---- pictures -----------------------------------------------------------------

// The order in which the coefficients of a 4x4 block are stored, as x + 4 * y.
constexpr std::array<std::array<int, 2>, 16> order{{{0, 0},
                                                    {0, 1},
                                                    {1, 0},
                                                    {2, 0},
                                                    {1, 1},
                                                    {0, 2},
                                                    {0, 3},
                                                    {1, 2},
                                                    {2, 1},
                                                    {3, 0},
                                                    {1, 3},
                                                    {2, 2},
                                                    {3, 1},
                                                    {2, 3},
                                                    {3, 2},
                                                    {3, 3}}};

class TileWriter {
  public:
    explicit TileWriter(int detail) {
        for (std::size_t i = 0; i < 16; ++i)
            size_[i] =
                (static_cast<float>(order[i][0] + order[i][1] + 1) * static_cast<float>(detail) +
                 32) /
                32;
        for (std::size_t k = 0; k < 4; ++k)
            for (std::size_t x = 0; x < 4; ++x)
                wave_[k][x] =
                    std::cos(static_cast<float>(k) * (2 * static_cast<float>(x) + 1) * pi / 8) *
                    std::sqrt(.5F) * (k ? 1.F : std::sqrt(.5F));
    }
    // 256 pixels as Y, I and Q.
    [[nodiscard]] std::vector<std::byte>
    write(const std::array<std::array<float, 3>, 256> &pixels) const {
        Bits bits;
        bits.bytes.push_back({}); // no single pixels
        const auto y_at = [&](int x, int y) {
            return pixels[static_cast<std::size_t>(y * 16 + x)][0];
        };
        for (int block = 0; block < 16; ++block) {
            std::array<float, 16> v;
            for (int i = 0; i < 16; ++i)
                v[static_cast<std::size_t>(i)] =
                    std::clamp(y_at(block % 4 * 4 + i % 4, block / 4 * 4 + i / 4) * 128.F + .9F,
                               0.F, 127.5F) -
                    64.F;
            put(bits, v, .42F);
        }
        for (std::size_t plane = 1; plane < 3; ++plane)
            for (int block = 0; block < 4; ++block) {
                std::array<float, 16> v;
                for (int i = 0; i < 16; ++i) {
                    const int x = block % 2 * 8 + i % 4 * 2, y = block / 2 * 8 + i / 4 * 2;
                    float sum = 0;
                    for (int d = 0; d < 4; ++d)
                        sum +=
                            pixels[static_cast<std::size_t>((y + d / 2) * 16 + x + d % 2)][plane];
                    // Chroma is floored to even steps, which one half makes up for.
                    v[static_cast<std::size_t>(i)] = sum / 4 * (plane == 1 ? 106.4F : 121.4F) + .5F;
                }
                put(bits, v, .36F);
            }
        return std::move(bits.bytes);
    }

  private:
    struct Bits {
        std::vector<std::byte> bytes;
        int left{};
        void put(unsigned value, int count) {
            for (int i = count - 1; i >= 0; --i) {
                if (!left) bytes.push_back({}), left = 8;
                --left;
                if (value >> static_cast<unsigned>(i) & 1U)
                    bytes.back() |= static_cast<std::byte>(1U << static_cast<unsigned>(left));
            }
        }
    };
    // The decoder adds samples in seven bits: one that leaves 0..127 through the
    // rounding of its waves would spill into the next and turn white to black.
    void put(Bits &bits, std::array<float, 16> v, float round) const {
        std::array<int, 16> level = levels(v, round);
        for (int pass = 0; pass < 12; ++pass) {
            bool fits = true;
            const auto shown = samples(level);
            for (std::size_t i = 0; i < 16; ++i) {
                if (shown[i] > 60.F) v[i] -= std::max(.6F, shown[i] - 60.F), fits = false;
                if (shown[i] < -61.F) v[i] += std::max(.6F, -61.F - shown[i]), fits = false;
            }
            if (fits) break;
            level = levels(v, round);
        }
        std::size_t last = 15;
        while (last > 0 && level[last] == 0) --last;
        bits.put(static_cast<unsigned>(level[0]) & 1023U, 10),
            bits.put(static_cast<unsigned>(last), 4);
        for (std::size_t k = 1; k <= last; ++k) {
            const int value = level[k];
            unsigned width = 0;
            while (value < -(1 << (1 + 2 * width)) || value >= 1 << (1 + 2 * width)) ++width;
            bits.put(width, 2);
            bits.put(static_cast<unsigned>(value) & ((1U << (2 + 2 * width)) - 1U),
                     static_cast<int>(2 + 2 * width));
        }
    }
    [[nodiscard]] std::array<float, 16> samples(const std::array<int, 16> &level) const {
        std::array<float, 16> v{};
        for (std::size_t k = 0; k < 16; ++k)
            for (std::size_t i = 0; level[k] && i < 16; ++i)
                v[i] += static_cast<float>(level[k]) * size_[k] *
                        wave_[static_cast<std::size_t>(order[k][0])][i / 4] *
                        wave_[static_cast<std::size_t>(order[k][1])][i % 4];
        return v;
    }
    [[nodiscard]] std::array<int, 16> levels(const std::array<float, 16> &v, float round) const {
        std::array<int, 16> level{};
        for (std::size_t k = 0; k < 16; ++k) {
            const auto fy = static_cast<std::size_t>(order[k][0]),
                       fx = static_cast<std::size_t>(order[k][1]);
            float sum = 0;
            for (std::size_t y = 0; y < 4; ++y)
                for (std::size_t x = 0; x < 4; ++x)
                    sum += v[y * 4 + x] * wave_[fy][y] * wave_[fx][x];
            const float q = sum / size_[k];
            level[k] =
                static_cast<int>(std::copysign(std::floor(std::abs(q) + (k ? round : .5F)), q));
            level[k] = std::clamp(level[k], -128, 127);
        }
        return level;
    }
    std::array<float, 16> size_{};
    std::array<std::array<float, 4>, 4> wave_{};
};

// ---- grids --------------------------------------------------------------------

template <typename Bounds>
void put_grid(Bytes &out, int dim, float extent, std::size_t items, const Bounds &bounds) {
    std::vector<std::vector<int>> cells(static_cast<std::size_t>(dim * dim));
    const float size = 2 * extent / static_cast<float>(dim);
    const auto cell = [&](float v) {
        return std::clamp(static_cast<int>(std::floor((v + extent) / size)), 0, dim - 1);
    };
    for (std::size_t i = 0; i < items; ++i) {
        const auto [low, high] = bounds(i);
        for (int y = cell(low.y); y <= cell(high.y); ++y)
            for (int x = cell(low.x); x <= cell(high.x); ++x)
                cells[static_cast<std::size_t>(y * dim + x)].push_back(static_cast<int>(i));
    }
    std::size_t first = 0;
    for (const auto &c : cells) out.u32(first), first += c.size();
    for (const auto &c : cells) out.put(static_cast<std::int16_t>(c.size()));
    out.u32(first);
    for (const auto &c : cells)
        for (const int i : c) out.put(static_cast<std::uint16_t>(i));
    out.align();
}

// ---- small map ------------------------------------------------------------------

constexpr int map_size = 155;
constexpr float stroke_radius = 1.85F;
// How far a route may reach from the centre. The drawings of the 35 original
// courses are 69 to 138 pixels on their longer side, and 106 in the median.
constexpr double route_reach = 50.0;

float map_scale(const Track &track) {
    if (!track.route_minimap) return 77.5F / track.extent;

    // Fit the projected road including shoulders.
    double reach = 1.0;
    for (const auto &v : track.vertices) {
        const auto p = mcr::formats::course_minimap_position(v.x, v.y, 1.0);
        constexpr auto origin = mcr::formats::course_minimap_origin;
        reach = std::max({reach, std::abs(p.x - origin), std::abs(p.y - origin)});
    }
    return static_cast<float>(route_reach / reach);
}

void stroke_route(const Path &path, float scale, std::vector<float> &cover) {
    const auto point = [&](float s) {
        const auto v = path.at(s).p;
        const auto p = mcr::formats::course_minimap_position(v.x, v.y, scale);
        return P2{static_cast<float>(p.x), static_cast<float>(p.y)};
    };
    const int count = std::max(1, static_cast<int>(std::ceil(path.length() / .06F)));
    auto a = point(0.0F);
    for (int i = 1; i <= count; ++i) {
        const auto b = point(path.length() * static_cast<float>(i) / static_cast<float>(count));
        const auto axis = b - a;
        const float axis_squared = dot(axis, axis);
        constexpr float margin = stroke_radius + .5F;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min(a.x, b.x) - margin)));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min(a.y, b.y) - margin)));
        const int x1 = std::min(map_size, static_cast<int>(std::ceil(std::max(a.x, b.x) + margin)));
        const int y1 = std::min(map_size, static_cast<int>(std::ceil(std::max(a.y, b.y) + margin)));
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const P2 p{static_cast<float>(x) + .5F, static_cast<float>(y) + .5F};
                const float t = axis_squared > 0
                                    ? std::clamp(dot(p - a, axis) / axis_squared, 0.F, 1.F)
                                    : 0.F;
                const float alpha = std::clamp(margin - length(p - (a + axis * t)), 0.F, 1.F);
                auto &pixel = cover[static_cast<std::size_t>(y * map_size + x)];
                pixel = std::max(pixel, alpha);
            }
        }
        a = b;
    }
}

std::vector<std::byte> small_map(const Track &track, float scale) {
    constexpr int size = map_size, fine = 4;
    std::vector<float> cover(size * size);
    if (track.route_minimap) {
        for (const auto &road : track.roads) stroke_route(road.path, scale, cover);
    } else {
        parallel(size, [&](int y) {
            for (int x = 0; x < size; ++x) {
                int many = 0;
                for (int s = 0; s < fine * fine; ++s) {
                    // The inverse of the marker's place on this map.
                    const float mx =
                        (static_cast<float>(x) + (static_cast<float>(s % fine) + .5F) / fine - 75.5F) /
                        scale;
                    const float my =
                        -(static_cast<float>(y) + (static_cast<float>(s / fine) + .5F) / fine - 75.5F) /
                        scale;
                    const float c = std::sqrt(.5F);
                    const P2 p{mx * c - my * c, mx * c + my * c};
                    many += !track.floors(p).empty();
                }
                cover[static_cast<std::size_t>(y * size + x)] =
                    static_cast<float>(many) / (fine * fine);
            }
        });
    }
    Bytes out;
    out.u32(size), out.u32(size);
    const auto table = out.size();
    for (int y = 0; y < size; ++y) out.u32(0);
    for (int y = 0; y < size; ++y) {
        out.set(table + static_cast<std::size_t>(y) * 4, out.size());
        for (int x = 0; x < size;) {
            const auto level = [&](int at) {
                return static_cast<int>(
                    std::lround(cover[static_cast<std::size_t>(y * size + at)] * 8));
            };
            const int value = level(x);
            int run = 1;
            while (x + run < size && run < 32 && level(x + run) == value) ++run;
            if (value > 0) {
                // How much of the pixel is road, in eighths; 0 stands for all of it.
                out.put(static_cast<std::uint8_t>(x));
                out.put(static_cast<std::uint8_t>((value & 7) << 5 | (run - 1)));
            }
            x += run;
        }
    }
    // Padding belongs to the last row. Use an off-mask X for any extra run.
    out.align(track.route_minimap ? std::byte{0xff} : std::byte{0});
    return out.data;
}

} // namespace

// ---- hidden places --------------------------------------------------------------

Tracer::Accept solid_only(const Scene &scene) {
    return [&scene](std::uint32_t t, float u, float v) {
        const auto &tri = scene.mesh.triangles[t];
        const auto &m = scene.materials[tri.material];
        if (m.ghost || m.glass) return false;
        if (!m.hole) return true;
        const auto &a = scene.mesh.vertices[tri.a], &b = scene.mesh.vertices[tri.b],
                   &c = scene.mesh.vertices[tri.c];
        const float w = 1 - u - v;
        return !m.hole(a.p * w + b.p * u + c.p * v, a.t * w + b.t * u + c.t * v);
    };
}

Cover find_cover(const Scene &scene, const Tracer &tracer, const Track &track, const Camera &camera,
                 const Coverage &coverage) {
    Cover cover{coverage.width * 16, coverage.height * 16, {}, 0};
    cover.code.resize(static_cast<std::size_t>(cover.width) *
                      static_cast<std::size_t>(cover.height));
    // The drivable faces alone, one mesh for the ground and one for bridges.
    std::array<Mesh, 2> meshes;
    for (const auto &f : track.faces) {
        auto &mesh = meshes[f.level > 0 ? 1 : 0];
        std::array<std::uint32_t, 3> v;
        for (std::size_t i = 0; i < 3; ++i)
            v[i] = mesh.vertex(track.vertices[static_cast<std::size_t>(f.v[i])], {0, 0, 1}, {});
        mesh.face(v[0], v[1], v[2]);
    }
    const std::array<Tracer, 2> floors{Tracer(meshes[0]), Tracer(meshes[1])};
    const Tracer::Accept solid = solid_only(scene);
    std::array<V, 8> reaches; // to the sides, up and down on the picture; low and high
    for (std::size_t i = 0; i < reaches.size(); ++i)
        reaches[i] = {i & 1U ? .11F : -.11F, i & 2U ? .11F : -.11F, i & 4U ? .13F : 0.F};
    std::atomic<int> conflicts{0};
    parallel(coverage.height, [&](int row) {
        for (int column = 0; column < coverage.width; ++column) {
            if (!coverage.at(column, row)) continue;
            for (int y = row * 16; y < row * 16 + 16; ++y)
                for (int x = column * 16; x < column * 16 + 16; ++x) {
                    const Ray ray =
                        camera.ray({static_cast<float>(x) + .5F, static_cast<float>(y) + .5F});
                    // Where along the view a car could be, on each kind of road:
                    // at a few heights between its wheels and its roof.
                    std::array<float, 2> near{1e9F, 1e9F};
                    std::array<V, 2> ground;
                    for (std::size_t level = 0; level < 2; ++level)
                        for (const float height : {.03F, .06F, .09F}) {
                            Ray low = ray;
                            low.o.z -= height;
                            const auto s = floors[level].first(low, 0, 1e9F);
                            if (s.any() && s.distance < near[level])
                                near[level] = s.distance,
                                ground[level] = low.o + low.d * s.distance;
                        }
                    // A car reaches over the edge of its road, by half its width and its
                    // height. Its wheels there are behind the barrier on the viewer's side.
                    // Its roof is in front of the one on the other side, so for that only
                    // what stands well before the car counts, such as a bridge.
                    std::array<float, 2> edge{1e9F, 1e9F};
                    for (std::size_t level = 0; level < 2; ++level)
                        if (near[level] > 1e8F)
                            for (const V &reach : reaches) {
                                const auto s = floors[level].first({ray.o - reach, ray.d}, 0, 1e9F);
                                const float before = reach.z > 0 ? .3F : .08F;
                                if (s.any())
                                    edge[level] = std::min(edge[level], s.distance - before);
                            }
                    if (std::min({near[0], near[1], edge[0], edge[1]}) > 1e8F) continue;
                    const auto seen = tracer.first(ray, 0, 1e9F, &solid);
                    // The road itself lies behind the car, by up to its height.
                    const auto hidden = [&](std::size_t level) {
                        return near[level] < 1e8F
                                   ? seen.distance < near[level] - .03F
                                   : edge[level] < 1e8F && seen.distance < edge[level];
                    };
                    int code = 0;
                    if (hidden(1)) {
                        code = 4;
                        // Beside the bridge that is only the road going on, not a fault.
                        if (near[0] < 1e8F && !hidden(0)) conflicts += near[1] < 1e8F, code = 0;
                    } else if (hidden(0)) {
                        code = 2;
                    }
                    const std::size_t top = near[1] < near[0] ? 1 : 0;
                    const float shade_threshold = scene.dynamic_lighting.enabled ? .04F : .3F;
                    if (near[top] < 1e8F && !hidden(top) &&
                        luminance(scene.sky.sun_color) > shade_threshold) {
                        const V start = ground[top] + V{0, 0, .05F};
                        if (tracer.blocked({start, scene.sky.sun}, 1e-3F, 1e9F, &solid)) code |= 1;
                    }
                    cover.code[static_cast<std::size_t>(y) * static_cast<std::size_t>(cover.width) +
                               static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(code);
                }
        }
    });
    cover.conflicts = conflicts;
    // Remove single stray pixels, which only cost space.
    for (int pass = 0; pass < 2; ++pass) {
        auto next = cover.code;
        parallel(cover.height - 2, [&](int row) {
            const int y = row + 1;
            for (int x = 1; x + 1 < cover.width; ++x) {
                std::array<int, 8> many{};
                for (int d = 0; d < 9; ++d)
                    ++many[cover.code[static_cast<std::size_t>(y + d / 3 - 1) *
                                          static_cast<std::size_t>(cover.width) +
                                      static_cast<std::size_t>(x + d % 3 - 1)] &
                           7U];
                const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(cover.width) +
                               static_cast<std::size_t>(x);
                if (many[cover.code[i] & 7U] <= 3)
                    next[i] = static_cast<std::uint8_t>(std::max_element(many.begin(), many.end()) -
                                                        many.begin());
            }
        });
        cover.code.swap(next);
    }
    return cover;
}

// ---- the file -------------------------------------------------------------------

std::vector<std::byte> write_course(const CourseParts &parts) {
    const Track &track = parts.track;
    const Coverage &coverage = parts.coverage;
    if (coverage.height > 512) throw std::runtime_error("the picture is too high");
    Bytes out;
    for (int i = 0; i < 8; ++i) out.u32(0);
    out.set(0, 752 * 256), out.set(4, 752); // what every original course states
    out.set(8, static_cast<std::size_t>(parts.detail));

    // Tiles, each different one once.
    const TileWriter writer(parts.detail);
    const auto tiles =
        static_cast<std::size_t>(coverage.width) * static_cast<std::size_t>(coverage.height);
    std::vector<std::vector<std::byte>> patterns(tiles);
    parallel(coverage.height, [&](int row) {
        for (int column = 0; column < coverage.width; ++column) {
            if (!coverage.at(column, row)) continue;
            std::array<std::array<float, 3>, 256> pixels;
            for (int i = 0; i < 256; ++i) {
                const V c = parts.picture.at(column * 16 + i % 16, row * 16 + i / 16);
                pixels[static_cast<std::size_t>(i)] = {
                    .299F * c.x + .587F * c.y + .114F * c.z,
                    .595716F * c.x - .274453F * c.y - .321263F * c.z,
                    .211456F * c.x - .522591F * c.y + .311135F * c.z};
            }
            patterns[static_cast<std::size_t>(row * coverage.width + column)] =
                writer.write(pixels);
        }
    });
    std::map<std::vector<std::byte>, std::size_t> known;
    std::vector<std::int32_t> offsets(tiles, -1);
    for (std::size_t i = 0; i < tiles; ++i) {
        if (patterns[i].empty()) continue;
        const auto [at, fresh] = known.try_emplace(patterns[i], out.size());
        if (fresh) out.data.insert(out.data.end(), patterns[i].begin(), patterns[i].end());
        offsets[i] = static_cast<std::int32_t>(at->second);
    }
    out.align();

    // Hidden places in squares of 32 pixels.
    const Cover &cover = parts.cover;
    const int columns = (cover.width + 31) / 32, rows = (cover.height + 31) / 32;
    const auto code_at = [&](int x, int y) {
        return x < cover.width && y < cover.height
                   ? static_cast<int>(cover.code[static_cast<std::size_t>(y) *
                                                     static_cast<std::size_t>(cover.width) +
                                                 static_cast<std::size_t>(x)])
                   : 0;
    };
    std::vector<int> cell_code;
    std::vector<std::size_t> cell_spans;
    for (int cy = 0; cy < rows; ++cy)
        for (int cx = 0; cx < columns; ++cx) {
            const int first = code_at(cx * 32, cy * 32);
            bool same = true;
            for (int i = 0; same && i < 1024; ++i)
                same = code_at(cx * 32 + i % 32, cy * 32 + i / 32) == first;
            cell_code.push_back(same ? first : -1), cell_spans.push_back(same ? 0 : out.size());
            if (same) continue;
            std::size_t last = 0;
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32;) {
                    const int code = code_at(cx * 32 + x, cy * 32 + y);
                    int end = x + 1; // the first pixel after the run, 32 at the edge of the square
                    while (end < 32 && code_at(cx * 32 + end, cy * 32 + y) == code) ++end;
                    if (code) {
                        out.put(static_cast<std::uint8_t>(y));
                        out.put(static_cast<std::uint8_t>(x | code << 5));
                        last = out.size();
                        out.put(static_cast<std::uint8_t>(end));
                    }
                    x = end;
                }
            out.data[last] |= std::byte{0x80};
        }
    out.align();
    out.set(28, out.size());
    for (const int v : {0, 0, columns, 0, rows}) out.u32(static_cast<std::size_t>(v));
    for (const int code : cell_code) out.put(static_cast<std::int8_t>(code));
    out.align();
    out.set(20, out.size()), out.set(24, cell_code.size());
    for (const auto at : cell_spans) out.u32(at);

    // Small map, then the geometry it is addressed with.
    const auto table_end = out.size();
    const float scale = map_scale(track);
    const auto map = small_map(track, scale);
    out.u32(0);
    const auto geometry = table_end + 12 + map.size();
    out.u32(geometry - (table_end - 0xf8));
    out.f32(scale);
    out.data.insert(out.data.end(), map.begin(), map.end());

    for (const V p : track.grid) out.vec(p);
    while (out.size() < geometry + 0xc0) out.u32(0);
    for (const float yaw : track.grid_yaw) out.f32(yaw);
    while (out.size() < geometry + 0x100) out.u32(0);
    out.u32(track.records.size());
    for (const auto &r : track.records) {
        out.vec(r.p), out.vec(r.way);
        out.put(static_cast<std::uint16_t>(r.thing)), out.put(static_cast<std::int16_t>(r.level));
    }
    constexpr int heights = 64;
    out.u32(heights);
    for (int y = 0; y < heights; ++y)
        for (int x = 0; x < heights; ++x) {
            const P2 p{(static_cast<float>(x) / heights * 2 - 1) * track.extent,
                       (static_cast<float>(y) / heights * 2 - 1) * track.extent};
            out.f32(track.fall ? track.fall(p) : -.5F);
        }
    out.f32(-parts.camera.origin.x), out.f32(parts.camera.origin.y);
    out.u32(parts.lamps.size());
    for (std::size_t i = 0; i < 4; ++i) {
        const Lamps l = i < parts.lamps.size() ? parts.lamps[i] : Lamps{};
        out.vec(l.red), out.vec(l.yellow), out.vec(l.green);
    }
    out.u32(static_cast<std::size_t>(parts.shadow_color)),
        out.u32(static_cast<std::size_t>(track.theme));
    out.align();
    // Small cells: one query of the game returns at most 400 faces, and roads
    // that bend and climb consist of many.
    constexpr int dim = 128;
    out.u32(0x7202), out.u32(dim), out.f32(2 * track.extent / dim), out.f32(track.extent);
    out.u32(track.vertices.size());
    for (const V p : track.vertices) out.vec(p);
    out.u32(track.faces.size());
    for (std::size_t i = 0; i < track.faces.size(); ++i) {
        const Face &f = track.faces[i];
        for (const int v : f.v) out.put(static_cast<std::int16_t>(v));
        for (const int b : f.beside) out.put(static_cast<std::int16_t>(b));
        out.put(static_cast<std::int8_t>(f.level)), out.put(static_cast<std::uint8_t>(f.flags));
        out.put(static_cast<std::int16_t>(i));
        out.u32(0), out.f32(0), out.f32(0);
    }
    const auto bounds = [](std::initializer_list<V> points) {
        P2 low{1e9F, 1e9F}, high{-1e9F, -1e9F};
        for (const V p : points)
            low = {std::min(low.x, p.x), std::min(low.y, p.y)},
            high = {std::max(high.x, p.x), std::max(high.y, p.y)};
        return std::pair{low, high};
    };
    put_grid(out, dim, track.extent, track.faces.size(), [&](std::size_t i) {
        const auto &v = track.faces[i].v;
        const auto at = [&](int k) {
            return track.vertices[static_cast<std::size_t>(v[static_cast<std::size_t>(k)])];
        };
        return bounds({at(0), at(1), at(2)});
    });
    out.f32(track.route().path.length()), out.u32(static_cast<std::size_t>(track.required)),
        out.u32(track.lines.size());
    for (const auto &l : track.lines) {
        out.vec(l.a), out.vec(l.b), out.f32(0), out.f32(1);
        out.u32(static_cast<std::size_t>(std::lround(l.left * 100)));
        out.put(static_cast<std::int16_t>(l.checkpoint)),
            out.put(static_cast<std::uint8_t>(l.kind)), out.put(std::uint8_t{0});
        for (int i = 0; i < 5; ++i) out.u32(0);
    }
    put_grid(out, dim, track.extent, track.lines.size(),
             [&](std::size_t i) { return bounds({track.lines[i].a, track.lines[i].b}); });

    // Rows of tiles last: the table of their bounds ends the file.
    out.set(12, out.size());
    std::vector<std::int32_t> low, high;
    for (int row = 0; row < 512; ++row) {
        int a = -1, b = -1;
        for (int column = 0; row < coverage.height && column < coverage.width; ++column)
            if (coverage.at(column, row)) a = a < 0 ? column : a, b = column;
        low.push_back(a), high.push_back(b);
        for (int column = a; a >= 0 && column <= b; ++column)
            out.put(offsets[static_cast<std::size_t>(row * coverage.width + column)]);
    }
    out.set(16, out.size());
    for (const auto v : low) out.put(v);
    for (const auto v : high) out.put(v);
    return std::move(out.data);
}

} // namespace studio

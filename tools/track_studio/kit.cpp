#include "kit.hpp"

namespace studio {

// ---- surfaces ---------------------------------------------------------------

Paint plain(V color, float variation, float scale) {
    return [=](const Hit &h, Look &l) {
        l.color = color * (1 + variation * 2 * (fbm(h.p * scale, 3) - .5F));
    };
}
Paint gloss(V color, float mirror, float shine, float size) {
    return [=](const Hit &h, Look &l) {
        l.color = color;
        const float edge = std::pow(1 - clamp01(dot(h.view, l.n)), 5.F);
        l.mirror = mirror + (1 - mirror) * edge * .5F, l.shine = shine, l.shine_size = size;
    };
}
Paint glowing(V color, float strength, V body) {
    return [=](const Hit &, Look &l) { l.color = body, l.glow = color * strength; };
}
Paint metal(V color, float mirror, float rough) {
    return [=](const Hit &h, Look &l) {
        l.color = color * (.8F + .4F * fbm(h.p * 14.F, 2, 5));
        l.mirror = mirror, l.rough = rough, l.shine = .6F, l.shine_size = 30;
    };
}
Paint planks(V color, float width, float length_, float gap, int axis) {
    return [=](const Hit &h, Look &l) {
        const float u = axis ? h.t.y : h.t.x, v = axis ? h.t.x : h.t.y;
        const int row = static_cast<int>(std::floor(v / width));
        const float shift = hash(row, 3) * length_;
        const int piece = static_cast<int>(std::floor((u + shift) / length_));
        const float grain = fbm(u * 9.F + hash(row, piece) * 50.F, v * 90.F, 3);
        l.color = color * (.72F + .5F * hash(row, piece, 7)) * (.75F + .5F * grain);
        const float dv = to_line(v, width), du = to_line(u + shift, length_);
        if (dv < gap * .5F || du < gap * .5F)
            l.color *= .22F;
        else if (dv < gap * 1.4F)
            l.color *= .75F;
        l.shine = .06F, l.shine_size = 20;
    };
}
Paint bricks(V color, V mortar, float width, float height, float gap) {
    return [=](const Hit &h, Look &l) {
        // Walls use the running length and the height; floors use both lengths.
        const bool floor = std::abs(h.g.z) > .7F;
        const float u = floor                               ? h.t.x
                        : std::abs(h.g.x) > std::abs(h.g.y) ? h.p.y
                                                            : h.p.x,
                    v = floor ? h.t.y : h.p.z;
        const int row = static_cast<int>(std::floor(v / height));
        const float shifted = u / width + (row & 1 ? .5F : 0.F);
        const int column = static_cast<int>(std::floor(shifted));
        const float fu = fract(shifted), fv = fract(v / height);
        const float edge = std::min(std::min(fu, 1 - fu) * width / height, std::min(fv, 1 - fv));
        const float body = smooth(gap * .4F, gap, edge);
        l.color = mix(
            mortar, color * (.7F + .55F * hash(row, column, 9)) * (.85F + .3F * fbm(h.p * 30.F, 2)),
            body);
    };
}
Paint concrete(V color, float joints) {
    return [=](const Hit &h, Look &l) {
        const float stain = fbm(h.p * 1.7F, 4, 21), fine = fbm(h.p * 26.F, 3, 4);
        l.color = color * (.72F + .34F * stain) * (.86F + .28F * fine);
        if (joints > 0) {
            const float d = std::min(to_line(h.t.x, joints), to_line(h.t.y, joints));
            if (d < .008F) l.color *= .5F;
        }
    };
}
Paint rock(V light, V dark, float scale) {
    return [=](const Hit &h, Look &l) {
        const V p = h.p * scale;
        const float layers = noise(p.z * 9.F + fbm(p * 1.5F, 3) * 3.F, 0, 3);
        const float n = fbm(p * 5.F, 4, 8);
        l.color = mix(dark, light, clamp01(.2F + .5F * n + .45F * (layers - .3F)));
        bump(l, h.p, .012F / scale, .09F / scale,
             [&](V q) { return fbm(q * (scale * 7.F), 4, 2); });
    };
}
Paint bark(V color) {
    return [=](const Hit &h, Look &l) {
        l.color = color * (.55F + .9F * fbm(V{h.p.x * 40.F, h.p.y * 40.F, h.p.z * 7.F}, 3));
    };
}
Paint leaves(V color, V other, float glow) {
    return [=](const Hit &h, Look &l) {
        const float pick = hash(static_cast<int>(h.t.z), 5);
        l.color = mix(color, other, pick) * (.75F + .5F * hash(static_cast<int>(h.t.z), 9));
        l.glow = l.color * glow * .25F;
    };
}
Paint checks(V a, V b, float size) {
    return [=](const Hit &h, Look &l) {
        const int i = static_cast<int>(std::floor(h.t.x / size + .001F)) +
                      static_cast<int>(std::floor(h.t.y / size + .001F));
        l.color = i & 1 ? a : b;
    };
}
Paint glass(V tint, float mirror) {
    return [=](const Hit &h, Look &l) {
        const float edge = std::pow(1 - clamp01(std::abs(dot(h.view, l.n))), 4.F);
        l.color = {}, l.mirror = clamp01(mirror + edge * .6F), l.through = tint * (1 - l.mirror),
        l.shine = 1.2F, l.shine_size = 120;
    };
}

float marking(const Hit &hit, const Markings &m) {
    const float s = hit.t.x, side = hit.t.y, half = hit.t.z / 2;
    float paint = 0;
    if (m.edge > 0 && std::abs(half - std::abs(side) - m.edge_in) < m.edge / 2) paint = 1;
    if (m.centre > 0 && std::abs(side) < m.centre / 2 + .004F &&
        fract(s / (m.dash + m.gap)) < m.dash / (m.dash + m.gap))
        paint = 1;
    if (paint > 0) paint = clamp01(1.25F - m.wear * 1.6F * fbm(hit.p * 16.F, 3, 77));
    return paint;
}

Paint asphalt(const Asphalt &look) {
    return [=](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float fine =
            noise(p.x * 70.F, p.y * 70.F, 1) * .6F + noise(p.x * 33.F, p.y * 33.F, 2) * .4F;
        const float broad = fbm(p.x * .9F, p.y * .9F, 4, 5);
        V c = look.color * (.82F + .3F * fine * look.grain) * (.8F + .4F * broad);
        // Where wheels run the road is darker and smoother.
        const float lane = h.t.z * .25F, track = std::abs(std::abs(std::abs(h.t.y) - lane) - .09F);
        c *= 1 - .12F * smooth(.06F, 0, track);
        if (look.patches > 0) { // repairs with sealed borders
            const Cells patch = cells(h.t.x * .42F, h.t.y * 1.1F, 31);
            if (hash(patch.id, 1) < look.patches * .35F) {
                const float a = std::abs(h.t.x * .42F - patch.centre.x) * 2.4F,
                            b = std::abs(h.t.y * 1.1F - patch.centre.y) * .9F;
                const float box = std::max(a / (.35F + .5F * hash(patch.id, 2)),
                                           b / (.12F + .16F * hash(patch.id, 3)));
                if (box < 1) c *= box > .95F ? .45F : .74F + .1F * fine;
            }
        }
        if (look.cracks > 0) {
            const float wander = fbm(p.x * 3.F, p.y * 3.F, 3, 9) * .8F;
            const Cells crack = cells(p.x * .8F + wander, p.y * .8F + wander, 12);
            if (crack.edge() < .012F && fbm(p.x * .7F, p.y * .7F, 2, 40) > 1 - look.cracks * .55F)
                c *= .45F;
        }
        const float paint = marking(h, look.marks);
        if (paint > 0) {
            const bool middle = std::abs(h.t.y) < look.marks.centre;
            c = mix(c, middle ? look.marks.centre_paint : look.marks.paint, paint * .92F);
        }
        l.color = c;
        if (look.mirror > 0) {
            const float wet = smooth(.35F, .62F, broad);
            l.mirror = look.mirror * (.25F + .75F * wet), l.rough = .05F + .1F * (1 - wet);
        }
        l.shine = look.shine, l.shine_size = 25;
    };
}

Paint dirt(V color, V dark, float ruts) {
    return [=](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 2.2F, p.y * 2.2F, 5, 14),
                    fine = fbm(p.x * 24.F, p.y * 24.F, 3, 6);
        const float lane = h.t.z * .2F;
        const float rut =
            smooth(.13F, .03F, std::abs(std::abs(h.t.y + .05F * std::sin(h.t.x * 1.3F)) - lane)) *
            ruts;
        V c = mix(dark, color, clamp01(.25F + .75F * n));
        c *= .78F + .44F * fine;
        c = mix(c, dark * .8F, rut * .55F);
        const Cells stones = cells(p.x * 15.F, p.y * 15.F, 3);
        if (hash(stones.id, 2) < .22F && stones.near < .28F) c = c * 1.35F + V{.02F, .02F, .02F};
        l.color = c;
        bump(l, h.p, .01F, .035F, [&](V q) { return fbm(q.x * 14.F, q.y * 14.F, 3, 6); });
    };
}
Paint painted_line(V color, float wear, float glow) {
    return [=](const Hit &h, Look &l) {
        l.color = color * (1 - wear * fbm(h.p * 18.F, 3, 50));
        l.glow = color * glow;
    };
}
int road_paint(Scene &scene, V color, float wear, float glow) {
    const int paint = scene.add([=](const Hit &h, Look &l) {
        const float worn = clamp01(fbm(h.p * 9.F, 4, 50) * 1.7F - .55F) * wear * 1.6F;
        const float road = clamp01(.07F + worn);
        l.color = color * (1 - road), l.glow = l.color * glow, l.through = V{road, road, road};
    });
    scene.material(paint).ghost = true;
    return paint;
}
int on_road(Scene &scene, int material) {
    scene.materials.push_back(scene.material(material));
    scene.materials.back().ghost = true;
    return static_cast<int>(scene.materials.size()) - 1;
}

// ---- land -------------------------------------------------------------------

Land::Land(const Track &track, Base base, float margin, float fade)
    : track_(track), base_(std::move(base)), margin_(margin), fade_(fade) {
    look();
}

namespace {
constexpr int view_size = 480;
constexpr float view_extent = 24, view_cell = 2 * view_extent / view_size;
} // namespace

void Land::look() {
    // Heights of the lowest road in each cell, then a march away from the viewer.
    constexpr float none = 1e6F;
    std::vector<float> road(view_size * view_size, none);
    view_.assign(view_size * view_size, none);
    for (const auto &f : track_.faces) {
        const V a = track_.vertices[static_cast<std::size_t>(f.v[0])],
                b = track_.vertices[static_cast<std::size_t>(f.v[1])],
                c = track_.vertices[static_cast<std::size_t>(f.v[2])];
        const int steps =
            2 + static_cast<int>(std::max({length(b - a), length(c - a), length(c - b)}) /
                                 (view_cell * .6F));
        for (int i = 0; i <= steps; ++i)
            for (int j = 0; i + j <= steps; ++j) {
                const V p = a + (b - a) * (static_cast<float>(i) / static_cast<float>(steps)) +
                            (c - a) * (static_cast<float>(j) / static_cast<float>(steps));
                const int x = static_cast<int>((p.x + view_extent) / view_cell),
                          y = static_cast<int>((p.y + view_extent) / view_cell);
                if (x < 0 || y < 0 || x >= view_size || y >= view_size) continue;
                auto &z = road[static_cast<std::size_t>(y * view_size + x)];
                z = std::min(z, p.z);
            }
    }
    // Height of the view ray per step along the ground.
    const V d = Camera::direction();
    const float rise = -d.z / std::hypot(d.x, d.y);
    parallel(view_size, [&](int y) {
        for (int x = 0; x < view_size; ++x) {
            float best = none;
            for (int side = -1; side <= 1; ++side)
                for (int i = 0; i < 260; ++i) { // one diagonal cell at a time
                    const int px = x - i + side, py = y + i + side;
                    if (px < 0 || py < 0 || px >= view_size || py >= view_size) continue;
                    const float z = road[static_cast<std::size_t>(py * view_size + px)];
                    if (z < none)
                        best = std::min(best,
                                        z + rise * std::max(0.F, static_cast<float>(i) * view_cell *
                                                                         std::sqrt(2.F) -
                                                                     .12F));
                }
            view_[static_cast<std::size_t>(y * view_size + x)] = best;
        }
    });
}
float Land::view(P2 p) const {
    const float x = std::clamp((p.x + view_extent) / view_cell - .5F, 0.F, view_size - 1.01F),
                y = std::clamp((p.y + view_extent) / view_cell - .5F, 0.F, view_size - 1.01F);
    const auto i = static_cast<std::size_t>(y) * view_size + static_cast<std::size_t>(x);
    return mix(mix(view_[i], view_[i + 1], fract(x)),
               mix(view_[i + view_size], view_[i + view_size + 1], fract(x)), fract(y));
}

bool Land::passes(const Road &road, float s) const {
    for (const auto &name : skipped_)
        if (road.name == name) return false;
    for (const auto &[name, span] : spans_)
        if (road.name == name)
            for (const float turn : {-road.path.length(), 0.F, road.path.length()})
                if (s >= span.from + turn && s <= span.to + turn) return false;
    return road.level.at(s, road.path.length()) < .5F && s >= road.from - .2F &&
           s <= road.to + .2F && road.gap.at(s, road.path.length()) < .5F;
}
float Land::at(P2 p) const {
    float z = base_(p);
    if (keeps_view_) {
        const float top = view(p) - .02F; // a soft minimum
        if (z > top - .15F)
            z = z > top + .15F ? top : top - (top + .15F - z) * (top + .15F - z) / .6F;
    }
    struct Pull {
        float weight, z;
    };
    std::array<Pull, 12> pulls;
    std::size_t many = 0;
    const auto pull = [&](float gap, float height) {
        const float w = 1 - smooth(margin_, margin_ + fade_, gap);
        if (w > 0 && many < pulls.size()) pulls[many++] = {w, height};
    };
    for (const auto &road : track_.roads) {
        const float reach = margin_ + fade_ + 2.2F;
        auto near = road.path.nearest(p, reach);
        if (near.distance > 1e8F) continue;
        // A road that crosses itself: also ask for the lower strand.
        for (int pass = 0; pass < 2; ++pass) {
            if (passes(road, near.s)) {
                const int side = near.side > 0 ? 1 : -1;
                const float half = road.half(near.s, side);
                const float over = std::clamp(near.side, -half, half);
                pull(near.distance - half, road.on(near.s, over).z - .014F);
            }
            const float low = near.z - .5F;
            if (pass == 0) near = road.path.nearest(p, reach, &low);
        }
    }
    for (const auto &area : track_.areas) {
        if (area.level > 0) continue;
        float gap = 1e9F;
        if (inside(p, area.outline))
            gap = 0;
        else
            for (std::size_t i = 0; i < area.outline.size(); ++i)
                gap = std::min(gap, to_segment(p, area.outline[i],
                                               area.outline[(i + 1) % area.outline.size()]));
        if (gap < margin_ + fade_) pull(gap, area.z(p) - .014F);
    }
    std::sort(pulls.begin(), pulls.begin() + static_cast<std::ptrdiff_t>(many),
              [](const Pull &a, const Pull &b) { return a.weight < b.weight; });
    for (std::size_t i = 0; i < many; ++i) z = mix(z, pulls[i].z, pulls[i].weight);
    return z;
}
namespace {
constexpr int quick_size = 1600;
}
float Land::quick(P2 p) const {
    std::call_once(table_->made, [&] {
        table_->heights.resize(static_cast<std::size_t>(quick_size) * quick_size);
        parallel(quick_size, [&](int y) {
            for (int x = 0; x < quick_size; ++x)
                table_->heights[static_cast<std::size_t>(y) * quick_size +
                                static_cast<std::size_t>(x)] =
                    at({(static_cast<float>(x) / quick_size * 2 - 1) * view_extent,
                        (static_cast<float>(y) / quick_size * 2 - 1) * view_extent});
        });
    });
    const auto &t = table_->heights;
    const auto place_of = [](float v) {
        return std::clamp((v / view_extent + 1) * .5F * quick_size, 0.F, quick_size - 1.01F);
    };
    const float x = place_of(p.x), y = place_of(p.y);
    const auto i = static_cast<std::size_t>(y) * quick_size + static_cast<std::size_t>(x);
    return mix(mix(t[i], t[i + 1], fract(x)),
               mix(t[i + quick_size], t[i + quick_size + 1], fract(x)), fract(y));
}
V Land::normal(P2 p, float step) const {
    return unit({at(p - P2{step, 0}) - at(p + P2{step, 0}),
                 at(p - P2{0, step}) - at(p + P2{0, step}), 2 * step});
}
float Land::gap(P2 p, float reach) const {
    float best = reach;
    for (const auto &road : track_.roads) {
        const auto near = road.path.nearest(p, reach + 1.5F);
        if (near.distance > 1e8F || near.s < road.from - .1F || near.s > road.to + .1F) continue;
        best = std::min(best, near.distance - road.half(near.s, near.side > 0 ? 1 : -1));
    }
    for (const auto &area : track_.areas) {
        if (inside(p, area.outline)) return -1;
        for (std::size_t i = 0; i < area.outline.size(); ++i)
            best = std::min(
                best, to_segment(p, area.outline[i], area.outline[(i + 1) % area.outline.size()]));
    }
    return best;
}
void Land::lay(Mesh &mesh, int material, P2 low, P2 high, float cell,
               const std::function<bool(P2)> &keep) const {
    mesh.use(material);
    mesh.sheet(
        low, high, static_cast<int>((high.x - low.x) / cell),
        static_cast<int>((high.y - low.y) / cell), [&](float x, float y) { return at({x, y}); },
        keep ? std::function<bool(float, float)>([&](float x, float y) { return keep({x, y}); })
             : std::function<bool(float, float)>{});
}

// ---- roads ------------------------------------------------------------------

void pave(Mesh &mesh, const Road &road, int material, const Pave &how) {
    mesh.use(material);
    const float length = road.path.length();
    const float from = std::max(how.from, road.from), to = how.to < 0 ? road.to : how.to;
    const int steps = std::max(2, static_cast<int>((to - from) / .05F));
    constexpr int columns = 7;
    struct Row {
        std::uint32_t first{};
        bool on{};
    };
    std::vector<Row> rows;
    for (int i = 0; i <= steps; ++i) {
        const float s = mix(from, to, static_cast<float>(i) / static_cast<float>(steps));
        const auto p = road.path.at(s);
        const bool on = road.gap.at(p.s, length) < .5F;
        const float left = (how.shoulders ? road.half(s, 1) : p.width / 2) + how.beyond;
        const float right = -(how.shoulders ? road.half(s, -1) : p.width / 2) - how.beyond;
        const float bank = p.bank + road.bank.at(p.s, length);
        const V up = unit(V{-p.climb * p.way.x, -p.climb * p.way.y, 1} - lift(p.left()) * bank);
        Row row{static_cast<std::uint32_t>(mesh.vertices.size()), on};
        for (int c = 0; c < columns; ++c) {
            const float side = mix(right, left, static_cast<float>(c) / (columns - 1));
            mesh.vertex(road.on(s, side, how.lift), up, {s, side, p.width});
        }
        if (how.thick > 0)
            for (const float side : {right, left})
                for (const bool low : {false, true}) {
                    const V out = lift(p.left()) * (side > 0 ? 1.F : -1.F);
                    mesh.vertex(road.on(s, side, how.lift - (low ? how.thick : 0)), out,
                                {s, side + (low ? 9.F : 8.F), p.width});
                }
        rows.push_back(row);
    }
    for (std::size_t i = 0; i + 1 < rows.size(); ++i) {
        const auto a = rows[i].first, b = rows[i + 1].first;
        if (!rows[i].on && !rows[i + 1].on) continue;
        for (std::uint32_t c = 0; c + 1 < columns; ++c)
            mesh.quad(a + c, b + c, b + c + 1, a + c + 1);
        if (how.thick <= 0) continue;
        const auto k = static_cast<std::uint32_t>(columns);
        mesh.quad(a + k + 1, b + k + 1, b + k, a + k);
        mesh.quad(a + k + 2, b + k + 2, b + k + 3, a + k + 3);
        mesh.quad(a + k + 3, b + k + 3, b + k + 1, a + k + 1);
        if (rows[i].on != (i > 0 && rows[i - 1].on))
            mesh.quad(a, a + columns - 1, a + k + 3, a + k + 1);
        if (rows[i + 1].on != (i + 2 < rows.size() && rows[i + 2].on))
            mesh.quad(b + columns - 1, b, b + k + 1, b + k + 3);
    }
}

void pave(Mesh &mesh, const Area &area, int material, float thick, float rise) {
    mesh.use(material);
    Track piece;
    // The same cut into triangles as the drivable surface, by its corners.
    std::vector<P2> loop = area.outline;
    float turn = 0;
    for (std::size_t i = 0; i < loop.size(); ++i)
        turn += cross(loop[i], loop[(i + 1) % loop.size()]);
    if (turn < 0) std::reverse(loop.begin(), loop.end());
    P2 low{1e9F, 1e9F}, high{-1e9F, -1e9F};
    for (const P2 p : loop)
        low = {std::min(low.x, p.x), std::min(low.y, p.y)},
        high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    const auto pieces = triangulate(loop);
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const P2 p : loop) mesh.vertex(lift(p, area.z(p) + rise), {0, 0, 1}, lift(p));
    for (std::size_t i = 0; i + 2 < pieces.size(); i += 3)
        mesh.face(first + static_cast<std::uint32_t>(pieces[i]),
                  first + static_cast<std::uint32_t>(pieces[i + 1]),
                  first + static_cast<std::uint32_t>(pieces[i + 2]));
    if (thick > 0)
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const P2 a = loop[i], b = loop[(i + 1) % loop.size()];
            const V p = lift(a, area.z(a) + rise), q = lift(b, area.z(b) + rise);
            const float l = length(b - a);
            const std::array<V, 4> corners{p - V{0, 0, thick}, q - V{0, 0, thick}, q, p},
                texture{V{0, 0, 0}, V{l, 0, 0}, V{l, thick, 0}, V{0, thick, 0}};
            mesh.flat(corners, texture);
        }
}

void stripe(Mesh &mesh, const Road &road, int material, float from, float to, float side,
            float width, float rise) {
    mesh.use(material);
    const int steps = std::max(1, static_cast<int>(std::abs(to - from) / .05F));
    std::uint32_t last = 0;
    for (int i = 0; i <= steps; ++i) {
        const float s = mix(from, to, static_cast<float>(i) / static_cast<float>(steps));
        const auto a = mesh.vertex(road.on(s, side - width / 2, rise), {0, 0, 1}, {s, 0, width});
        mesh.vertex(road.on(s, side + width / 2, rise), {0, 0, 1}, {s, width, width});
        if (i) mesh.quad(last, a, a + 1, last + 1);
        last = a;
    }
}

// ---- lines and fences ---------------------------------------------------------

Line3 beside(const Wall &wall, float out, float up) {
    Line3 line;
    line.closed = wall.closed;
    const auto n = wall.points.size();
    for (std::size_t i = 0; i < n; ++i) {
        const V p = wall.points[i];
        const V a = wall.closed ? wall.points[(i + n - 1) % n] : wall.points[i ? i - 1 : 0];
        const V b = wall.closed ? wall.points[(i + 1) % n] : wall.points[std::min(i + 1, n - 1)];
        const P2 u = unit(flat(p - a)), v = unit(flat(b - p));
        P2 way = length(flat(p - a)) < 1e-6F ? v : length(flat(b - p)) < 1e-6F ? u : unit(u + v);
        const float stretch = 1.F / std::max(.5F, dot(way, v));
        line.points.push_back(p - lift(left_of(way)) * (out * stretch) + V{0, 0, up});
    }
    return line;
}
Line3 beside(const Road &road, float from, float to, float side, float up, float step) {
    Line3 line;
    const int steps = std::max(2, static_cast<int>((to - from) / step));
    for (int i = 0; i <= steps; ++i)
        line.points.push_back(
            road.on(mix(from, to, static_cast<float>(i) / static_cast<float>(steps)), side, up));
    return line;
}
float length(const Line3 &line) {
    float sum = 0;
    for (std::size_t i = 0; i + (line.closed ? 0 : 1) < line.points.size(); ++i)
        sum += length(line.points[(i + 1) % line.points.size()] - line.points[i]);
    return sum;
}
void every(const Line3 &line, float step, const std::function<void(const Frame &, int)> &put,
           float start) {
    const float whole = length(line);
    if (whole < 1e-4F) return;
    const int many = std::max(1, static_cast<int>(std::round((whole - start) / step)));
    const float even = (whole - start) / static_cast<float>(many);
    float walked = 0;
    int next = 0;
    const int last = line.closed ? many - 1 : many;
    for (std::size_t i = 0; i + (line.closed ? 0 : 1) < line.points.size(); ++i) {
        const V a = line.points[i], b = line.points[(i + 1) % line.points.size()];
        const float l = length(b - a);
        while (next <= last && start + even * static_cast<float>(next) <= walked + l + 1e-4F) {
            const float t =
                l > 0 ? clamp01((start + even * static_cast<float>(next) - walked) / l) : 0;
            const P2 way = unit(flat(b - a));
            put(place(mix(a, b, t), std::atan2(way.y, way.x)), next), ++next;
        }
        walked += l;
    }
}
void sweep(Mesh &mesh, const Line3 &line, std::span<const P2> profile, bool round,
           bool closed_profile) {
    const auto n = line.points.size();
    if (n < 2) return;
    const auto rings = n + (line.closed ? 1 : 0);
    const auto pieces = profile.size() - (closed_profile ? 0 : 1);
    std::vector<P2> normal(profile.size());
    for (std::size_t i = 0; i < pieces; ++i) {
        const P2 d = unit(profile[(i + 1) % profile.size()] - profile[i]), out{-d.y, d.x};
        normal[i] = normal[i] + out,
        normal[(i + 1) % profile.size()] = normal[(i + 1) % profile.size()] + out;
    }
    for (std::size_t j = 0; j < pieces; ++j) {
        const P2 a = profile[j], b = profile[(j + 1) % profile.size()];
        const P2 d = unit(b - a), own{-d.y, d.x};
        const P2 na = round ? unit(normal[j]) : own,
                 nb = round ? unit(normal[(j + 1) % profile.size()]) : own;
        const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
        float s = 0;
        for (std::size_t i = 0; i < rings; ++i) {
            const V p = line.points[i % n];
            const V before =
                line.closed ? line.points[(i + n - 1) % n] : line.points[i ? i - 1 : 0];
            const V after =
                line.closed ? line.points[(i + 1) % n] : line.points[std::min(i + 1, n - 1)];
            const P2 u = unit(flat(p - before)), v = unit(flat(after - p));
            const P2 way = length(flat(p - before)) < 1e-6F  ? v
                           : length(flat(after - p)) < 1e-6F ? u
                                                             : unit(u + v);
            const V out = lift(left_of(way)) * -(1.F / std::max(.5F, dot(way, v)));
            if (i) s += length(p - line.points[(i - 1) % n]);
            mesh.vertex(p + out * a.x + V{0, 0, a.y}, unit(out * na.x + V{0, 0, na.y}),
                        {s, a.y, a.x});
            mesh.vertex(p + out * b.x + V{0, 0, b.y}, unit(out * nb.x + V{0, 0, nb.y}),
                        {s, b.y, b.x});
        }
        for (std::uint32_t i = 0; i + 1 < rings; ++i) {
            const auto v = first + i * 2;
            mesh.quad(v, v + 2, v + 3, v + 1);
        }
    }
}

void guard_rail(Mesh &mesh, const Line3 &line, int rail, int post, float height) {
    mesh.use(rail);
    const float h = height;
    sweep(mesh, line,
          {{0, h * .45F},
           {-.012F, h * .56F},
           {0, h * .7F},
           {-.012F, h * .86F},
           {0, h},
           {.012F, h},
           {.012F, h * .45F}},
          false);
    mesh.use(post);
    every(line, .4F, [&](const Frame &f, int) {
        mesh.box(f, {-.012F, -.045F, -.06F}, {.012F, -.02F, h * .95F});
    });
}
void wood_fence(Mesh &mesh, const Line3 &line, int wood, float height, float spacing, int rails) {
    mesh.use(wood);
    for (int i = 0; i < rails; ++i) {
        const float h = height * (1 - .42F * static_cast<float>(i));
        sweep(mesh, line, {{-.008F, h - .025F}, {-.008F, h}, {.008F, h}, {.008F, h - .025F}}, false,
              true);
    }
    every(line, spacing, [&](const Frame &f, int i) {
        const float tall = height * (1.12F + .1F * hash(i, 5));
        mesh.box(f.turned((hash(i, 2) - .5F) * .2F), {-.014F, -.03F, -.08F}, {.014F, -.006F, tall});
    });
}
void kerb(Mesh &mesh, const Line3 &line, int material, float width, float height) {
    mesh.use(material);
    sweep(mesh, line,
          {{0, -.02F}, {0, height * .6F}, {width * .2F, height}, {width, height}, {width, -.05F}},
          false);
}
void stone_wall(Mesh &mesh, const Line3 &line, int material, Random &random, float height,
                float size) {
    mesh.use(material);
    for (float z = 0; z < height; z += size * .62F)
        every(
            line, size * .95F,
            [&](const Frame &f, int) {
                const float s = size * random(.85F, 1.15F);
                boulder(mesh,
                        f.at({random(-.01F, .01F), -.045F + random(-.01F, .01F), z + size * .3F}),
                        {s * .62F, s * .5F, s * .42F}, random, 3, .2F);
            },
            random(0, size * .5F));
}
void rope_fence(Mesh &mesh, const Line3 &line, int post, int rope, float height, float spacing) {
    std::vector<V> tops;
    mesh.use(post);
    every(line, spacing, [&](const Frame &f, int) {
        mesh.cylinder(f.moved({0, -.02F, -.08F}), .016F, height + .1F, 8);
        tops.push_back(f.at({0, -.02F, height}));
    });
    if (line.closed && !tops.empty()) tops.push_back(tops.front());
    mesh.use(rope);
    for (const float low : {.0F, .45F})
        for (std::size_t i = 0; i + 1 < tops.size(); ++i) {
            std::array<V, 7> bow;
            for (std::size_t j = 0; j < 7; ++j) {
                const float t = static_cast<float>(j) / 6;
                bow[j] = mix(tops[i], tops[i + 1], t) -
                         V{0, 0, height * low + .1F * spacing * 4 * t * (1 - t)};
            }
            mesh.tube(bow, .006F, 5);
        }
}
void tyre_wall(Mesh &mesh, const Line3 &line, int tyre, int stripe) {
    every(line, .1F, [&](const Frame &f, int i) {
        mesh.use(i / 6 % 2 ? stripe : tyre);
        for (int k = 0; k < 2; ++k)
            mesh.torus(f.moved({0, -.05F, .022F + .042F * static_cast<float>(k)}), .03F, .021F, 12,
                       7);
    });
}

// ---- plants and rocks -----------------------------------------------------------

void foliage(Mesh &mesh, V centre, V size, int leaves, float leaf, Random &random) {
    for (int i = 0; i < leaves; ++i) {
        const float z = random(-1, 1), a = random(0, 2 * pi), r = std::sqrt(1 - z * z);
        const V d{r * std::cos(a), r * std::sin(a), z};
        const float deep = std::pow(random(), .35F);
        const V p = centre + V{d.x * size.x, d.y * size.y, d.z * size.z} * deep;
        // Leaves lie like shingles, with some disorder.
        const V n = unit(d + V{random(-.7F, .7F), random(-.7F, .7F), random(-.2F, .9F)});
        const Frame f = along(p, n);
        const float turn = random(0, 2 * pi), s = leaf * random(.6F, 1.3F);
        const V u = f.x * std::cos(turn) + f.y * std::sin(turn), v = cross(n, u);
        const V shade = unit(d * .8F + n * .5F);
        const float id = static_cast<float>(random.pick(4000));
        const auto q = mesh.vertex(p - u * s, shade, {0, 0, id});
        mesh.vertex(p - v * (s * .5F), shade, {0, 0, id}),
            mesh.vertex(p + u * s, shade, {0, 0, id}),
            mesh.vertex(p + v * (s * .5F), shade, {0, 0, id});
        mesh.quad(q, q + 1, q + 2, q + 3);
    }
}
void broadleaf(Mesh &mesh, const Frame &f, int bark, int leaf, float height, Random &random,
               float dense) {
    mesh.use(bark);
    const float trunk = height * random(.32F, .42F);
    const V foot = f.at({0, 0, -.05F}),
            fork = f.at({random(-.05F, .05F) * height, random(-.05F, .05F) * height, trunk});
    mesh.rod(foot, fork, height * .035F, 7, height * .022F);
    const int crowns = 5 + random.pick(3);
    std::vector<std::pair<V, float>> balls;
    for (int i = 0; i < crowns; ++i) {
        const float a =
            2 * pi * (static_cast<float>(i) + random(-.3F, .3F)) / static_cast<float>(crowns);
        const float out = i == 0 ? 0.F : height * random(.12F, .24F);
        const V c = f.at(
            {std::cos(a) * out, std::sin(a) * out, height * (i == 0 ? .8F : random(.5F, .74F))});
        mesh.rod(fork, c, height * .016F, 5, height * .006F);
        balls.push_back({c, height * random(.15F, .22F)});
    }
    mesh.use(leaf);
    for (const auto &[c, r] : balls)
        foliage(mesh, c, {r, r, r * .8F}, static_cast<int>(230 * dense), height * .032F, random);
}
void pine(Mesh &mesh, const Frame &f, int bark, int leaf, float height, Random &random,
          int layers) {
    mesh.use(bark);
    mesh.rod(f.at({0, 0, -.06F}), f.at({0, 0, height * .95F}), height * .028F, 7, height * .004F);
    mesh.use(leaf);
    const int tiers = std::max(layers, 7);
    for (int i = 0; i < tiers; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(tiers);
        const float z = height * (.14F + .82F * t), r = height * .28F * (1.F - t * .90F);
        const int fingers = 11 + static_cast<int>(8 * (1.F - t));
        const float turn = random(0, 6);
        for (int k = 0; k < fingers; ++k) {
            const float a = turn + 2 * pi * (static_cast<float>(k) + random(-.22F, .22F)) /
                                       static_cast<float>(fingers);
            const float l = r * random(.72F, 1.18F);
            const float w = pi * r / static_cast<float>(fingers) * random(1.1F, 1.6F);
            const float drop = l * random(.40F, .65F);
            const V top = f.at({0, 0, z + height * .09F});
            const V tip = f.at({std::cos(a) * l, std::sin(a) * l, z - drop * .55F});
            const V side = f.dir({-std::sin(a), std::cos(a), 0}) * w;
            const V middle = f.at({std::cos(a) * l * .58F, std::sin(a) * l * .58F, z - drop * .1F});
            const V n = unit(f.dir({std::cos(a) * .9F, std::sin(a) * .9F, .95F}));
            const float id = static_cast<float>(random.pick(4000));
            const auto v = mesh.vertex(top, n, {0, 0, id});
            mesh.vertex(middle - side, unit(n - side * (.7F / std::max(1e-4F, w))), {0, 0, id}),
                mesh.vertex(tip, unit(n - V{0, 0, .25F}), {0, 0, id});
            mesh.vertex(middle + side, unit(n + side * (.7F / std::max(1e-4F, w))), {0, 0, id});
            mesh.face(v, v + 1, v + 2), mesh.face(v, v + 2, v + 3);
        }
    }
    // Crown tufts break up the geometric silhouette.
    foliage(mesh, f.at({0, 0, height * .46F}), {height * .19F, height * .19F, height * .34F},
            std::max(60, static_cast<int>(130 * height)), height * .026F, random);
}
void palm(Mesh &mesh, const Frame &f, int bark, int leaf, float height, Random &random) {
    std::vector<V> stem;
    std::vector<float> radii;
    const float lean = random(-.18F, .18F) * height, over = random(-.18F, .18F) * height;
    for (int i = 0; i <= 10; ++i) {
        const float t = static_cast<float>(i) / 10;
        stem.push_back(f.at({lean * t * t, over * t * t, height * t - .04F}));
        radii.push_back(height * mix(.034F, .02F, t) * (i % 2 ? 1.08F : .95F));
    }
    mesh.use(bark);
    mesh.tube(stem, radii, 7);
    mesh.use(leaf);
    const V crown = stem.back();
    const int fronds = 11 + random.pick(4);
    for (int k = 0; k < fronds; ++k) {
        const float a =
            2 * pi * (static_cast<float>(k) + random(-.3F, .3F)) / static_cast<float>(fronds);
        const float l = height * random(.42F, .56F), rise = random(.1F, .5F);
        const V out{std::cos(a), std::sin(a), 0}, side{-std::sin(a), std::cos(a), 0};
        const float id = static_cast<float>(random.pick(4000));
        constexpr int parts = 9;
        for (int j = 0; j < parts; ++j) {
            const auto at = [&](float t) {
                return crown + out * (l * t) + V{0, 0, l * (rise * t * 1.6F - 1.15F * t * t)};
            };
            const float t0 = static_cast<float>(j) / parts,
                        t1 = static_cast<float>(j + 1) / parts - .02F;
            const float w = l * .15F * std::sin(pi * clamp01(t0 * .85F + .14F));
            for (const float s : {-1.F, 1.F}) {
                const V a0 = at(t0), a1 = at(t1),
                        tip = at(clamp01(t1 + .06F)) + side * (s * w) - V{0, 0, w * .5F};
                const V tip0 = at(clamp01(t0 + .05F)) + side * (s * w) - V{0, 0, w * .5F};
                const V n = unit(V{0, 0, 1} + side * (s * .5F) + out * .3F);
                const auto v = mesh.vertex(a0, n, {0, 0, id});
                mesh.vertex(a1, n, {0, 0, id}), mesh.vertex(tip, n, {0, 0, id}),
                    mesh.vertex(tip0, n, {0, 0, id});
                mesh.quad(v, v + 1, v + 2, v + 3);
            }
        }
    }
}
void cactus(Mesh &mesh, const Frame &f, int material, float height, Random &random) {
    mesh.use(material);
    const float r = height * .092F;
    const auto fluted_arm = [&](std::vector<V> points, float radius) {
        std::vector<float> radii(points.size(), radius);
        const V end = points.back(), way = unit(end - points[points.size() - 2]);
        for (const float t : {.5F, .8F, 1.F})
            points.push_back(end + way * (radius * t)),
                radii.push_back(radius * std::sqrt(std::max(.0F, 1.F - t * t)));
        // Vertical ribs catch sunlight and shadows like real saguaros.
        constexpr int sides = 16;
        std::uint32_t last = 0;
        for (std::size_t i = 0; i < points.size(); ++i) {
            const V dir = unit(i + 1 < points.size() ? points[i + 1] - points[i]
                                                     : points[i] - points[i - 1]);
            const Frame ring = along(points[i], dir);
            const std::uint32_t first = static_cast<std::uint32_t>(mesh.vertices.size());
            const float taper = i + 3 < points.size() ? 1.F : .4F;
            for (int k = 0; k <= sides; ++k) {
                const float a = 2.F * pi * static_cast<float>(k % sides) / sides;
                const float rib = 1.F + .16F * taper * std::cos(a * 8.F);
                const float d_rib = -.16F * taper * 8.F * std::sin(a * 8.F);
                const V radial = ring.x * std::cos(a) + ring.y * std::sin(a);
                const V tang = ring.y * std::cos(a) - ring.x * std::sin(a);
                const V n = unit(radial * rib - tang * (d_rib * .22F));
                mesh.vertex(points[i] + radial * (radii[i] * rib), n,
                            {static_cast<float>(i), a, 0});
            }
            if (i > 0)
                for (int k = 0; k < sides; ++k)
                    mesh.quad(last + static_cast<std::uint32_t>(k),
                              last + static_cast<std::uint32_t>(k + 1),
                              first + static_cast<std::uint32_t>(k + 1),
                              first + static_cast<std::uint32_t>(k));
            last = first;
        }
    };
    fluted_arm({f.at({0, 0, -.04F}), f.at({0, 0, height * .48F}), f.at({0, 0, height})}, r);
    const int arms = 2 + random.pick(2);
    const float base_a = random(0, 2 * pi);
    for (int i = 0; i < arms; ++i) {
        const float a = base_a + static_cast<float>(i) * (2.F * pi / static_cast<float>(arms)) +
                        random(-.45F, .45F);
        const float z = height * random(.28F, .54F), out = height * random(.20F, .29F),
                    up = height * random(.22F, .42F);
        std::vector<V> p;
        for (const auto &[o, h] : {std::pair{0.F, 0.F},
                                   {out * .65F, .02F * height},
                                   {out * .95F, .08F * height},
                                   {out, .17F * height},
                                   {out, up}})
            p.push_back(f.at({std::cos(a) * o, std::sin(a) * o, z + h}));
        fluted_arm(p, r * .74F);
    }
}
void barrel_cactus(Mesh &mesh, const Frame &f, int material, float radius, Random &random) {
    mesh.use(material);
    const float h = radius * random(1.15F, 1.55F);
    mesh.blob(f.moved({0, 0, h * .44F}).sized({radius, radius, h * .55F}), 1.F, 10, [](V d) {
        const float a = std::atan2(d.y, d.x);
        const float equatorial = 1.F - d.z * d.z;
        return .14F * equatorial * std::cos(a * 10.F);
    });
}
void tuft(Mesh &mesh, V foot, int blades, float height, Random &random, float spread) {
    for (int i = 0; i < blades; ++i) {
        const float a = random(0, 2 * pi), out = random(0, spread), l = height * random(.6F, 1.2F),
                    w = height * .06F;
        const V p = foot + V{std::cos(a) * out, std::sin(a) * out, -.01F};
        const V side{-std::sin(a) * w, std::cos(a) * w, 0},
            tip = p + V{std::cos(a) * l * .45F, std::sin(a) * l * .45F, l};
        const V n = unit(V{std::cos(a) * .4F, std::sin(a) * .4F, 1});
        const float id = static_cast<float>(random.pick(4000));
        const auto v = mesh.vertex(p - side, n, {0, 0, id});
        mesh.vertex(p + side, n, {0, 0, id}), mesh.vertex(tip, n, {0, 0, id});
        mesh.face(v, v + 1, v + 2);
    }
}
void boulder(Mesh &mesh, V centre, V size, Random &random, int detail, float rough) {
    const auto seed = static_cast<std::uint32_t>(random.pick(100000));
    const Frame f = place(centre, random(0, 6)).pitched(random(-.35F, .35F));
    const int mesh_detail = std::max(detail, 7);
    mesh.blob(Frame{f.o, f.x * size.x, f.y * size.y, f.z * size.z}, 1.F, mesh_detail, [&](V d) {
        // Sharper cleavage planes and rock grain keep boulders angular, not smooth blobs.
        float cut = 1.F;
        for (int i = 0; i < 11; ++i) {
            const V n = unit(
                {hash(i, 1, 0, seed) - .5F, hash(i, 2, 0, seed) - .5F, hash(i, 3, 0, seed) - .5F});
            const float facing = dot(d, n);
            if (facing > .08F) cut = std::min(cut, (.62F + .34F * hash(i, 4, 0, seed)) / facing);
        }
        const float crag =
            (fbm(d * 3.1F + V{static_cast<float>(seed % 97U), 0, 0}, 4, seed) - .5F) * 1.15F;
        return (std::min(cut, 1.F) - 1.F) + rough * crag;
    });
}
void scatter(Random &random, int tries, P2 low, P2 high, float apart,
             const std::function<bool(P2)> &fits, const std::function<void(P2)> &put) {
    std::vector<P2> taken;
    for (int i = 0; i < tries; ++i) {
        const P2 p{random(low.x, high.x), random(low.y, high.y)};
        if (!fits(p)) continue;
        bool free = true;
        for (auto t = taken.rbegin(); free && apart > 0 && t != taken.rend(); ++t)
            free = length(*t - p) > apart;
        if (!free) continue;
        if (apart > 0) taken.push_back(p);
        put(p);
    }
}

namespace {
// Procedural late-90s arcade motorsport graphic artwork in UV space [0,1]x[0,1].
// Left ~28% holds a crisp graphic emblem; the rest combines dynamic stripes,
// badges, checks, and trims so signs read like authentic trackside graphics.
V paint_ad_graphic(AdTheme theme, P2 uv, V bg, V accent, V ink, float aspect) {
    const float u = clamp01(uv.x), v = clamp01(uv.y);
    // Emblem-centered local coordinates scaled by panel aspect so circles stay round.
    const float ex = (u - .165F) * aspect;
    const float ey = v - .52F;
    const float er = std::hypot(ex, ey);
    const float eang = std::atan2(ey, ex);
    V c = bg;

    // Subtle metallic border pin-line.
    const bool border = u < .014F || u > .986F || v < .04F || v > .96F;

    switch (theme) {
    case AdTheme::oil: {
        // Crimson base + golden diagonal speed slash + bottom checkered strip + oil drop crest.
        const float slash = u * .85F + v * .45F;
        if (slash > .95F && slash < 1.08F) c = accent;
        if (slash > 1.11F && slash < 1.16F) c = ink;
        if (v < .17F) {
            const bool chk = (static_cast<int>(std::floor(u * 20.F)) +
                              static_cast<int>(std::floor(v * 14.F))) % 2 == 0;
            c = chk ? rgb(0xeee8d8) : rgb(0x181a1f);
        }
        // Circular badge + golden oil drop silhouette.
        if (er < .33F) c = rgb(0x181a20);
        if (er < .30F && er > .25F) c = accent;
        const float dy = ey + .04F;
        const float drop_w = .14F * smooth(.22F, -.12F, dy) * smooth(-.20F, -.06F, dy);
        if (dy > -.19F && dy < .21F && std::abs(ex) < drop_w) c = accent;
        if (dy > -.11F && dy < .02F && std::abs(ex + .035F) < .025F) c = ink;
        break;
    }
    case AdTheme::tires: {
        // Asphalt navy + slanted yellow corner wedge + tyre chevron treads + 5-spoke wheel.
        if (u + v * .55F > 1.18F) c = accent;
        if (v > .84F) c = accent;
        if (u > .84F && v < .84F) {
            const float tr = fract((v * 5.5F) + std::abs(u - .92F) * 4.5F);
            if (tr < .42F) c = rgb(0x181b22);
        }
        // Tyre + 5-spoke silver alloy wheel on left.
        if (er < .33F) c = rgb(0x14161a);
        if (er < .31F && er > .24F && std::sin(eang * 14.F) > .2F) c = rgb(0x2d323a);
        if (er < .21F) c = rgb(0xd0d4dc);
        if (er < .18F && er > .065F) {
            const float spoke = std::abs(std::sin(eang * 2.5F));
            if (spoke > .34F) c = rgb(0x232730);
        }
        if (er < .065F) c = accent;
        break;
    }
    case AdTheme::spark: {
        // Cobalt blue + twin angled racing stripes + jagged golden lightning bolt in diamond.
        if (v < .18F) c = accent;
        if (v >= .18F && v < .24F) c = ink;
        if (u - v * .35F > .74F) c = mix(bg, accent, .55F);
        // Tilted diamond shield + jagged lightning bolt.
        const float diam = std::abs(ex) + std::abs(ey) * .92F;
        if (diam < .36F) c = rgb(0x101c34);
        if (diam < .33F && diam > .28F) c = ink;
        const bool upper_bolt = ey >= -.01F && ey < .25F && std::abs(ex - (.06F - ey * .55F)) < .055F;
        const bool lower_bolt = ey > -.25F && ey <= .03F && std::abs(ex - (-.06F - ey * .55F)) < .055F;
        if (upper_bolt || lower_bolt) c = rgb(0xffd842);
        break;
    }
    case AdTheme::soda: {
        // Vivid arcade red + cream sunburst rays + curved white soda ribbon wave + bullseye crest.
        const float ray = std::sin(eang * 9.F);
        if (ray > .25F) c = mix(bg, accent, .28F);
        const float wave = .24F + .075F * std::sin(u * 8.5F - .8F);
        if (std::abs(v - wave) < .055F) c = ink;
        if (std::abs(v - wave + .065F) < .024F) c = accent;
        // Bullseye crest on left.
        if (er < .33F) c = ink;
        if (er < .26F) c = bg;
        if (er < .17F) c = accent;
        if (er < .085F) c = ink;
        break;
    }
    case AdTheme::chrono: {
        // British racing green + gold double pinstripe + checkered corner + stopwatch dial.
        if ((v > .08F && v < .12F) || (v > .88F && v < .92F)) c = accent;
        if (u > .82F && v > .60F) {
            const bool chk = (static_cast<int>(std::floor(u * 22.F)) +
                              static_cast<int>(std::floor(v * 14.F))) % 2 == 0;
            c = chk ? rgb(0xf0ece0) : rgb(0x16181c);
        }
        // Stopwatch dial + crown + clock hands.
        if (std::abs(ex) < .055F && ey > .26F && ey < .37F) c = accent;
        if (er < .31F) c = accent;
        if (er < .25F) c = rgb(0xf2eee2);
        if (er < .23F && er > .19F && std::abs(std::sin(eang * 6.F)) < .18F) c = rgb(0x1c2026);
        const bool hand1 = ey > 0.F && ey < .18F && std::abs(ex) < .022F;
        const bool hand2 = ex > 0.F && ex < .14F && std::abs(ey - ex * .55F) < .022F;
        if (hand1 || hand2 || er < .04F) c = rgb(0xb8241e);
        break;
    }
    case AdTheme::brakes: {
        // Charcoal slate + twin red diagonal speed slashes + drilled brake rotor & red caliper.
        const float sl = u - v * .38F;
        if ((sl > .68F && sl < .76F) || (sl > .80F && sl < .85F)) c = accent;
        if (er < .32F) c = rgb(0xadb4be);
        if (er < .13F) c = rgb(0x282c34);
        if (er > .16F && er < .28F) {
            const float hole_r = std::abs(er - .22F);
            const float hole_a = std::abs(std::sin(eang * 4.F));
            if (hole_r < .022F && hole_a < .22F) c = rgb(0x181b20);
        }
        // Red caliper hugging the right arc of the rotor.
        if (er > .21F && er < .35F && ex > .08F && std::abs(ey) < .24F) c = accent;
        break;
    }
    case AdTheme::stereo: {
        // Deep indigo + slanted cyan edge + 7-bar graphic equalizer waveform on left.
        if (v < .16F) c = mix(bg, accent, .65F);
        if (u > .88F) c = accent;
        if (u > .045F && u < .31F && v > .20F && v < .86F) {
            const float bx = (u - .045F) / .265F * 7.F;
            const int bar = std::clamp(static_cast<int>(bx), 0, 6);
            static constexpr float heights[7]{.38F, .72F, .94F, .58F, .86F, .46F, .66F};
            const float frac = fract(bx);
            const float bh = (v - .20F) / .66F;
            if (frac > .18F && frac < .84F && bh < heights[bar]) {
                const bool seg = fract(bh * 7.F) > .22F;
                if (seg)
                    c = bh > .72F ? rgb(0xf05238) : bh > .42F ? rgb(0xf2c840) : rgb(0x38d8d0);
            }
        }
        break;
    }
    case AdTheme::fuel: {
        // Midnight navy + burnt orange diagonal surge + racing flame badge on left.
        if (v < .20F || u + v * .45F > 1.14F) c = accent;
        if (er < .33F) c = rgb(0x141e30);
        if (er < .31F && er > .26F) c = accent;
        // Twin-tongue racing flame silhouette.
        const float fy = ey + .20F;
        if (fy > 0.F && fy < .44F) {
            const float sway = .05F * std::sin(fy * 14.F);
            const float fw = .17F * std::sin(clamp01(fy / .44F) * pi);
            if (std::abs(ex - sway) < fw) c = rgb(0xe85a1c);
            if (fy < .30F && std::abs(ex - sway * .6F) < fw * .52F) c = rgb(0xffd848);
        }
        break;
    }
    }

    if (border) c = mix(c, rgb(0x20242c), .55F);
    return c;
}
} // namespace

void sponsor_hoarding(Work &work, const Line3 &line, float height, float panel_len, bool glow) {
    sponsor_hoarding(work, std::span(&line, 1), height, panel_len, glow);
}
void sponsor_hoarding(Work &work, std::span<const Line3> lines, float height, float panel_len,
                      bool glow) {
    struct Ad {
        const char *name;
        int bg, stripe, ink;
        AdTheme theme;
    };
    static constexpr std::array<Ad, 8> ads{{
        {"OILCO 99", 0x8e1c1a, 0xe4be40, 0xf4f0e4, AdTheme::oil},
        {"GRIPPA", 0x1a2638, 0xe6be32, 0xf2f0e4, AdTheme::tires},
        {"ZAPPER", 0x173a6b, 0xeb7e24, 0xf4f4ec, AdTheme::spark},
        {"FIZZO!", 0xb61e22, 0xf2d268, 0xf8f4e8, AdTheme::soda},
        {"KRONOMAT", 0x17442c, 0xdcb848, 0xf2eee0, AdTheme::chrono},
        {"STOP-GT", 0x252a32, 0xc82a22, 0xf0eee4, AdTheme::brakes},
        {"BASSLINE", 0x1d1f3e, 0x36b8c8, 0xf0f4f8, AdTheme::stereo},
        {"OCTANA", 0x1a2844, 0xd86220, 0xf4eee2, AdTheme::fuel},
    }};
    auto &s = work.scene;
    auto &m = work.mesh();
    const int frame_mat = s.add(metal(rgb(0x3a3e44), .12F, .35F));
    std::array<int, 8> bg_mat{}, ink_mat{};
    const float panel_aspect = std::max(2.2F, panel_len / std::max(.05F, height));
    for (std::size_t i = 0; i < ads.size(); ++i) {
        const V bg = rgb(ads[i].bg), st = rgb(ads[i].stripe), ink_c = rgb(ads[i].ink);
        const AdTheme theme = ads[i].theme;
        const float em = glow ? .26F : 0.F;
        bg_mat[i] = s.add([bg, st, ink_c, theme, em, panel_aspect](const Hit &h, Look &l) {
            const float wear = .86F + .20F * fbm(h.p * 18.F, 3, 41);
            l.color = paint_ad_graphic(theme, {h.t.x, h.t.y}, bg, st, ink_c, panel_aspect) * wear;
            l.glow = l.color * em;
            l.shine = .08F;
        });
        ink_mat[i] = s.add([ink_c, em](const Hit &h, Look &l) {
            l.color = ink_c * (.90F + .14F * noise(h.p * 30.F, 12));
            l.glow = l.color * (em * 1.15F);
        });
    }
    const V to_cam = -Camera::direction();
    int idx = 0;
    for (const Line3 &line : lines) line_up(
        line, panel_len, .04F,
        [&](const Frame &f, float len) {
            const std::size_t slot = static_cast<std::size_t>(idx++) % ads.size();
            const auto &ad = ads[slot];
            const float half = len * .485F;
            m.use(frame_mat);
            for (const float x : {-half + .02F, half - .02F})
                m.box(f, {x - .01F, -.03F, -.07F}, {x + .01F, -.01F, height + .005F});
            m.box(f, {-half, -.014F, .005F}, {half, .014F, height});
            // UV-mapped front graphic face visible to the camera, never mirrored.
            const float front = dot(f.y, to_cam) >= 0.F ? 1.F : -1.F;
            const V face_n = f.y * front;
            const V right = dot(f.x, cross(V{0, 0, 1}, face_n)) >= 0.F ? f.x : -f.x;
            const Frame face_f{f.at({0, front * .016F, .005F}), right, f.z, face_n};
            m.use(bg_mat[slot]);
            const std::array<V, 4> corners{face_f.at({-half, 0, 0}), face_f.at({half, 0, 0}),
                                           face_f.at({half, height - .005F, 0}),
                                           face_f.at({-half, height - .005F, 0})};
            const std::array<V, 4> uv_tex{V{0, 0, 0}, V{1, 0, 0}, V{1, 1, 0}, V{0, 1, 0}};
            m.flat(corners, uv_tex);
            // Offset wordmark to the right of the left-side graphic emblem.
            const Frame text_f{f.at({0, front * .019F, height * .28F}) + right * (len * .115F),
                               right, f.z, face_n};
            const float th =
                std::min(height * .46F, len * .58F / std::max(1.F, text_width(ad.name, 1.F)));
            letters(m, text_f, ad.name, th, ink_mat[slot], .5F);
        },
        // Where no whole panel fits there is none: an empty frame looks broken.
        .28F, {});
}

void billboard(Work &work, V foot, const std::string &brand, const std::string &tag,
               V background, V stripe_color, V ink_color, int post, float width, float height,
               float leg, float yaw, bool lit_panel, AdTheme theme) {
    auto &s = work.scene;
    auto &m = work.mesh();
    const float em = lit_panel ? .34F : 0.F;
    const float aspect = std::max(1.6F, width / std::max(.1F, height));
    const int face_mat =
        s.add([background, stripe_color, ink_color, theme, em, aspect](const Hit &h, Look &l) {
            const float wear = .86F + .20F * fbm(h.p * 14.F, 3, 55);
            l.color =
                paint_ad_graphic(theme, {h.t.x, h.t.y}, background, stripe_color, ink_color, aspect) *
                wear;
            l.glow = l.color * em;
            l.shine = .07F;
        });
    const int trim_mat = s.add(metal(rgb(0x2d3138), .14F, .35F));
    const int text_mat = s.add([ink_color, em](const Hit &h, Look &l) {
        l.color = ink_color * (.90F + .14F * noise(h.p * 26.F, 8));
        l.glow = l.color * (em * 1.25F);
    });
    const Frame f = facing(foot, yaw);
    const float hw = width * .5F;
    // Twin support posts + diagonal struts + catwalk rail.
    m.use(post);
    for (const float x : {-hw * .62F, hw * .62F}) {
        m.box(f, {x - .022F, -.12F, -.05F}, {x + .022F, leg + height * .85F, -.012F});
        m.rod(f.at({x, leg + height * .55F, -.04F}), f.at({x, -.08F, -.22F}), .012F, 6);
    }
    // Framed panel with lower trim lip.
    m.use(trim_mat);
    m.box(f, {-hw - .028F, leg - .028F, -.030F}, {hw + .028F, leg + height + .028F, .005F});
    m.box(f, {-hw - .03F, leg - .03F, .005F}, {hw + .03F, leg - .005F, .048F});
    m.use(face_mat);
    const std::array<V, 4> corners{f.at({-hw, leg, .008F}), f.at({hw, leg, .008F}),
                                   f.at({hw, leg + height, .008F}),
                                   f.at({-hw, leg + height, .008F})};
    const std::array<V, 4> uv_tex{V{0, 0, 0}, V{1, 0, 0}, V{1, 1, 0}, V{0, 1, 0}};
    m.flat(corners, uv_tex);
    // Offset wordmark & tagline to the right of the left-side graphic emblem.
    const float tx = width * .135F;
    const float max_h = tag.empty() ? height * .42F : height * .31F;
    const float bh = std::min(max_h, width * .60F / std::max(1.F, text_width(brand, 1.F)));
    letters(m, f.moved({tx, leg + height * (tag.empty() ? .32F : .46F), .012F}), brand, bh,
            text_mat, .5F);
    if (!tag.empty()) {
        const float th =
            std::min(height * .15F, width * .58F / std::max(1.F, text_width(tag, 1.F)));
        letters(m, f.moved({tx, leg + height * .23F, .012F}), tag, th, text_mat, .5F);
    }
    if (lit_panel) {
        // Three gooseneck top flood fixtures illuminating the sign face at night.
        for (const float x : {-hw * .58F, 0.F, hw * .58F}) {
            m.use(trim_mat);
            m.rod(f.at({x, leg + height + .02F, -.01F}), f.at({x, leg + height + .075F, .13F}),
                  .008F, 5);
            m.box(f, {x - .03F, leg + height + .06F, .11F}, {x + .03F, leg + height + .09F, .15F});
            if (x != 0.F)
                work.scene.lights.push_back(
                    {f.at({x, leg + height + .05F, .15F}), rgb(0xffe0b2) * .48F, 1.8F, .03F});
        }
    }
}

void floodlight_tower(Work &work, V foot, float yaw, int post, int bulb, V color, float height,
                      float strength, float reach, bool red_beacon) {
    auto &m = work.mesh();
    const Frame f = place(foot, yaw);
    // Tapered steel mast + base plinth + cross-head bank of 3 floodlight housings.
    m.use(post);
    m.box(f, {-.075F, -.075F, -.18F}, {.075F, .075F, .08F});
    m.rod(f.at({-.042F, 0, -.05F}), f.at({-.018F, 0, height}), .014F, 6);
    m.rod(f.at({.042F, 0, -.05F}), f.at({.018F, 0, height}), .014F, 6);
    for (int i = 1; i < 4; ++i) {
        const float z = height * static_cast<float>(i) / 4.F;
        const float w = mix(.042F, .018F, static_cast<float>(i) / 4.F);
        m.rod(f.at({-w, 0, z}), f.at({w, 0, z + .14F}), .007F, 5);
    }
    m.box(f, {-.17F, -.03F, height - .03F}, {.17F, .04F, height + .05F});
    m.use(bulb);
    for (const float x : {-.11F, 0.F, .11F})
        m.box(f, {x - .036F, .035F, height - .02F}, {x + .036F, .052F, height + .04F});
    if (red_beacon) {
        const int red = work.scene.add(glowing(rgb(0xff2820), 4.5F, rgb(0x801010)));
        m.use(red).box(f, {-.02F, -.02F, height + .06F}, {.02F, .02F, height + .11F});
    }
    Light light;
    light.p = f.at({0, .14F, height - .04F});
    light.color = color * strength;
    light.reach = reach;
    light.size = .05F;
    work.scene.lights.push_back(light);
}

// ---- race furniture ---------------------------------------------------------------

int checker(Work &work, float size) {
    return work.scene.add(checks(rgb(0xf2f2ee), rgb(0x161616), size));
}

void lamp_row(Work &work, V first, V step, int box, int count) {
    Mesh &mesh = work.mesh();
    for (int i = 0; i < std::min(count, 4); ++i) {
        const V p = first + step * static_cast<float>(i);
        mesh.use(box);
        // Facing the viewer and the waiting car.
        mesh.box(place(p), {-.03F, -.03F, -.06F}, {.03F, .03F, .16F});
        const V out = -Camera::direction() * .05F;
        work.lamps.push_back(
            {p + V{0, 0, .115F} + out, p + V{0, 0, .05F} + out, p + V{0, 0, -.015F} + out});
    }
}

void start_gantry(Work &work, const Gantry &look) {
    Mesh &mesh = work.mesh();
    const Road &road = work.track.route();
    const auto at = road.path.at(work.track.start);
    const float half = std::max(road.half(at.s, 1), road.half(at.s, -1)) + look.beyond;
    const Frame f = at.frame();
    mesh.use(look.post);
    constexpr float leg = .05F;
    for (const float side : {-half, half}) {
        // An open tower of four bars with crosses.
        for (const float x : {-leg, leg})
            for (const float y : {-leg, leg})
                mesh.beam(f.at({x, side + y, -.1F}), f.at({x, side + y, look.height}), .014F,
                          .014F);
        const int parts = std::max(3, static_cast<int>(look.height / .12F));
        for (int i = 0; i < parts; ++i) {
            const float a = look.height * static_cast<float>(i) / static_cast<float>(parts),
                        b = look.height * static_cast<float>(i + 1) / static_cast<float>(parts);
            for (const float y : {-leg, leg})
                mesh.beam(f.at({-leg, side + y, a}), f.at({leg, side + y, b}), .008F, .008F);
            for (const float x : {-leg, leg})
                mesh.beam(f.at({x, side - leg, a}), f.at({x, side + leg, b}), .008F, .008F);
        }
    }
    mesh.use(look.board);
    mesh.box(f, {-leg - .01F, -half - leg, look.height},
             {leg + .01F, half + leg, look.height + .16F});
    mesh.use(look.checks);
    for (const float x : {-leg - .013F, leg + .013F}) {
        const float dir = x < 0 ? -1.F : 1.F;
        const std::array<V, 4> corners{f.at({x, dir * half, look.height + .015F}),
                                       f.at({x, -dir * half, look.height + .015F}),
                                       f.at({x, -dir * half, look.height + .145F}),
                                       f.at({x, dir * half, look.height + .145F})};
        const std::array<V, 4> texture{V{0, 0, 0}, V{2 * half, 0, 0}, V{2 * half, .13F, 0},
                                       V{0, .13F, 0}};
        mesh.flat(corners, texture);
    }
    const V middle = f.at({0, 0, look.height + .23F}), along_ = f.dir({0, .16F, 0});
    lamp_row(work, middle - along_ * 1.5F, along_, look.lamp);
}

void start_marks(Work &work, int white, int checks_) {
    Mesh &mesh = work.mesh();
    const Road &road = work.track.route();
    const float s = work.track.start, width = road.path.at(s).width;
    white = on_road(work.scene, white), checks_ = on_road(work.scene, checks_);
    stripe(mesh, road, checks_, s, s + .125F, 0, width);
    // Brackets where the cars wait.
    for (std::size_t i = 0; i < 8; ++i) {
        const Frame f = place(work.track.grid[i], work.track.grid_yaw[i]);
        const auto near = road.path.nearest(flat(work.track.grid[i]));
        if (std::abs(near.side) > near.width / 2 - .12F) continue;
        mesh.use(white);
        const auto bar = [&](float x0, float y0, float x1, float y1) {
            mesh.flat({f.at({x0, y0, .003F}), f.at({x1, y0, .003F}), f.at({x1, y1, .003F}),
                       f.at({x0, y1, .003F})});
        };
        bar(.21F, -.09F, .225F, .09F), bar(.13F, -.09F, .21F, -.078F), bar(.13F, .078F, .21F, .09F);
    }
}
void finish_line(Work &work, int white, int checks_) {
    const Road &road = work.track.route();
    const float s = work.track.finish >= 0 ? work.track.finish : work.track.start;
    white = on_road(work.scene, white), checks_ = on_road(work.scene, checks_);
    stripe(work.mesh(), road, checks_, s, s + .25F, 0, road.path.at(s).width);
    stripe(work.mesh(), road, white, s - .05F, s - .02F, 0, road.path.at(s).width);
}

void chevrons(Mesh &mesh, const Road &road, float s, float side, int material, float size,
              int count, float step) {
    mesh.use(material);
    for (int i = 0; i < count; ++i) {
        const float a = s + step * static_cast<float>(i);
        const auto at = [&](float ahead, float over) {
            return road.on(a + ahead, side + over, .004F);
        };
        const float t = size * .45F;
        mesh.flat({at(0, -size), at(t, -size), at(size + t, 0), at(size, 0)});
        mesh.flat({at(size, 0), at(size + t, 0), at(t, size), at(0, size)});
    }
}

namespace {
// A splash with points around it: how the original marks its traps. The texture
// runs from 0 in the middle to 1 at the points.
void splash(Mesh &mesh, const Frame &f, float size, std::uint32_t seed, int points = 11) {
    const auto corner = [&](int i) {
        const int k = i % (2 * points);
        const float a = pi * (static_cast<float>(k) + .5F * hash(k, 1, 2, seed)) /
                        static_cast<float>(points);
        const float far = k % 2 ? .62F + .14F * hash(k, 3, 4, seed) : .86F + .24F * hash(k, 5, 6, seed);
        return V{std::cos(a) * size * far, std::sin(a) * size * far, .004F};
    };
    for (int i = 0; i < 2 * points; ++i) {
        const std::array<V, 3> place{f.at({0, 0, .004F}), f.at(corner(i)), f.at(corner(i + 1))};
        const std::array<V, 3> texture{V{0, 0, 0}, V{1, 0, 0}, V{1, 0, 0}};
        mesh.flat(place, texture);
    }
}
} // namespace

void paint_records(Work &work, bool splashes) {
    Mesh &mesh = work.mesh();
    const int green = work.scene.add(painted_line(rgb(0x28e060), .1F, .55F));
    const int red = work.scene.add(painted_line(rgb(0xff3020), .1F, .55F));
    const int oil = work.scene.add([](const Hit &h, Look &l) {
        l.color = V{.006F, .006F, .009F}, l.mirror = .25F, l.rough = .06F;
        l.glow = hsv(fract(h.t.x * 3 + fbm(h.p * 9.F, 2)), .6F, .12F) * .4F;
    });
    const int glue = work.scene.add(gloss(rgb(0xd9b93a), .06F, .8F));
    const int magma = work.scene.add([](const Hit &h, Look &l) {
        // Plain bright red, as the original paints it, with a little of the heat below.
        const float heat = smooth(.50F, .74F, fbm(h.p.x * 17.F, h.p.y * 17.F, 3, 71));
        l.color = mix(V{.60F, .010F, .012F}, V{.85F, .16F, .01F}, .55F * heat), l.shine = .3F;
        l.glow = mix(V{.34F, .004F, .004F}, V{.95F, .17F, .01F}, .55F * heat);
    });
    const int ice = work.scene.add([](const Hit &h, Look &l) {
        // Blue, crossed by white scratches.
        const float across = fbm(h.p.x * 9.F + h.p.y * 5.F, h.p.y * 34.F, 3, 73),
                    along = fbm(h.p.x * 34.F, h.p.y * 9.F - h.p.x * 5.F, 3, 74);
        const float pale = clamp01(smooth(.50F, .64F, across) + smooth(.52F, .66F, along));
        l.color = mix(V{.070F, .135F, .62F}, V{.56F, .66F, .95F}, .85F * pale);
        l.mirror = .10F, l.rough = .05F, l.shine = .8F, l.shine_size = 70;
    });
    const auto rimmed = [&](V color, V rim, float shine) {
        return work.scene.add([=](const Hit &h, Look &l) {
            const float worn = fbm(h.p.x * 21.F, h.p.y * 21.F, 3, 75);
            // A pale edge, and the shadow under it.
            const float edge = smooth(.66F, .74F, h.t.x);
            l.color = color * (.88F + .24F * worn) + rim * edge;
            l.color = l.color * (1 - .96F * smooth(.84F, .90F, h.t.x));
            l.shine = shine, l.shine_size = 40;
        });
    };
    const int oil_splash = rimmed({.004F, .005F, .007F}, {.030F, .033F, .038F}, .4F),
              glue_splash = rimmed(rgb(0xd2a650), {.16F, .15F, .12F}, .25F);
    for (const int m : {green, red, oil, glue, magma, ice, oil_splash, glue_splash})
        work.scene.material(m).ghost = true;
    for (const auto &r : work.track.records) {
        const float yaw = std::atan2(r.way.y, r.way.x);
        const Frame f = Frame{r.p}.turned(yaw).pitched(std::atan(r.way.z));
        if (r.thing == Thing::booster || r.thing == Thing::brake) {
            mesh.use(r.thing == Thing::booster ? green : red);
            const float d = r.thing == Thing::booster ? 1.F : -1.F;
            for (const float x : {-.13F, -.05F, .03F}) {
                const auto at = [&](float ahead, float over) {
                    return f.at({(x + ahead) * d, over * d, .005F});
                };
                mesh.flat({at(0, -.075F), at(.045F, -.075F), at(.105F, 0), at(.06F, 0)});
                mesh.flat({at(.06F, 0), at(.105F, 0), at(.045F, .075F), at(0, .075F)});
            }
        } else if (r.thing == Thing::ice || r.thing == Thing::magma) {
            const bool cold = r.thing == Thing::ice;
            const int seed = static_cast<int>(r.p.x * 100 + r.p.y * 37);
            splash(mesh.use(cold ? ice : magma), f, cold ? .20F : .15F,
                   static_cast<std::uint32_t>(seed));
        } else if (splashes) {
            const int seed = static_cast<int>(r.p.x * 100 + r.p.y * 37);
            splash(mesh.use(r.thing == Thing::glue ? glue_splash : oil_splash), f, .14F,
                   static_cast<std::uint32_t>(seed), 7);
        } else {
            mesh.use(r.thing == Thing::glue ? glue : oil);
            std::vector<V> corners;
            const int seed = static_cast<int>(r.p.x * 100 + r.p.y * 37);
            for (int i = 0; i < 22; ++i) {
                const float a = 2 * pi * static_cast<float>(i) / 22;
                const float size =
                    .13F * (.75F + .5F * noise(std::cos(a) * 1.7F + 9, std::sin(a) * 1.7F + 9,
                                               static_cast<std::uint32_t>(seed)));
                corners.push_back(f.at({std::cos(a) * size * 1.25F, std::sin(a) * size, .004F}));
            }
            mesh.flat(corners);
        }
    }
}

void bend_signs(Work &work, const Road &road, float from, float to, int side, int board, int post,
                float out, float step, float size) {
    Mesh &mesh = work.mesh();
    for (float s = from; s <= to; s += step) {
        const auto p = road.path.at(s);
        const float edge = static_cast<float>(side) * (road.half(s, side) + out);
        const Frame f = place(road.on(s, edge), p.yaw() + pi);
        const float wide = .09F * size, low = .1F, high = low + .14F * size;
        mesh.use(post);
        mesh.box(f, {-.01F, -.01F, -.1F}, {.01F, .01F, high - .04F});
        mesh.use(board);
        // The chevrons point into the bend, for the driver and, on the back,
        // for someone who looks on.
        const float flip = side > 0 ? .09F : -.09F;
        const auto face = [&](float x, float turn) {
            const std::array<V, 4> corners{
                f.at({x, -wide * turn, low}), f.at({x, wide * turn, low}),
                f.at({x, wide * turn, high}), f.at({x, -wide * turn, high})};
            const std::array<V, 4> texture{V{-flip * turn, 0, 0}, V{flip * turn, 0, 0},
                                           V{flip * turn, .14F, 0}, V{-flip * turn, .14F, 0}};
            mesh.flat(corners, texture);
        };
        face(.014F, 1), face(-.014F, -1);
    }
}

namespace {
bool within(const std::vector<Span> &spans, float s, float length) {
    for (const auto &span : spans)
        for (const float turn : {-length, 0.F, length})
            if (s >= span.from + turn && s <= span.to + turn) return true;
    return false;
}
} // namespace

void lane(Work &work, const Road &road, const Lane &look) {
    Mesh &mesh = work.mesh();
    const float length = road.path.length(), pitch = look.dash + look.gap;
    const auto free = [&](float s) { return road.exists(s) && !within(look.skip, s, length); };
    // A line without a break, wherever there is a road to paint.
    const auto line = [&](int material, float from, float to, float width, const auto &side) {
        constexpr float step = .1F;
        float begin = -1;
        for (float s = from; s < to + step; s += step) {
            const bool on = s < to && free(s) && free(std::min(to, s + step));
            if (on && begin < 0) begin = s;
            if (on || begin < 0) continue;
            const float end = std::min(s, to);
            const int steps = std::max(1, static_cast<int>((end - begin) / .06F));
            mesh.use(material);
            std::uint32_t last = 0;
            for (int i = 0; i <= steps; ++i) {
                const float a = mix(begin, end, static_cast<float>(i) / static_cast<float>(steps));
                const auto v = mesh.vertex(road.on(a, side(a) - width / 2, look.rise), {0, 0, 1},
                                           {a, 0, width});
                mesh.vertex(road.on(a, side(a) + width / 2, look.rise), {0, 0, 1},
                            {a, width, width});
                if (i) mesh.quad(last, v, v + 1, last + 1);
                last = v;
            }
            begin = -1;
        }
    };
    if (look.centre >= 0) {
        // Dashes on the straights, and one line through every bend.
        std::vector<Span> solid;
        for (const auto &bend : bends(road))
            solid.push_back(
                {std::max(road.from, bend.from - .05F), std::min(road.to, bend.to + .05F)});
        for (const auto &span : solid)
            line(look.centre, span.from, span.to, look.width, [](float) { return 0.F; });
        const int many = std::max(1, static_cast<int>(std::round((road.to - road.from) / pitch)));
        const float even = (road.to - road.from) / static_cast<float>(many);
        for (int i = 0; i < many; ++i) {
            const float a = road.from + even * static_cast<float>(i), b = a + look.dash;
            if (free(a) && free(b) && free((a + b) / 2) && !within(solid, a - .1F, length) &&
                !within(solid, (a + b) / 2, length) && !within(solid, b + .1F, length))
                stripe(mesh, road, look.centre, a, b, 0, look.width, look.rise);
        }
    }
    if (look.edge < 0) return;
    for (const float side : {-1.F, 1.F})
        line(look.edge, road.from, road.to, look.edge_width,
             [&](float s) { return side * (road.path.at(s).width / 2 - look.edge_in); });
}

std::vector<Bend> bends(const Road &road, float sharp, float turn) {
    std::vector<Bend> all;
    constexpr float step = .06F;
    float sum = 0;
    int quiet = 0;
    Bend now;
    const auto finish = [&] {
        if (now.outside && std::abs(sum) > turn) all.push_back(now);
        now = {}, sum = 0, quiet = 0;
    };
    for (float s = road.from; s < road.to; s += step) {
        const float bend = road.path.at(s).bend;
        const int outside = bend > sharp ? -1 : bend < -sharp ? 1 : 0;
        if (now.outside && (outside == -now.outside || (outside == 0 && ++quiet > 6))) finish();
        if (!outside) continue;
        if (!now.outside) now = {s, s, outside};
        now.to = s, sum += bend * step, quiet = 0;
    }
    finish();
    return all;
}

void lane_arrow(Mesh &mesh, const Road &road, int material, float at, float middle, float turn,
                float rise) {
    mesh.use(material);
    const auto spot = [&](P2 p) { return road.on(at + p.x, middle + p.y * turn, rise); };
    const auto shape = [&](std::vector<P2> corners) {
        if (turn < 0) std::reverse(corners.begin(), corners.end());
        std::vector<V> places;
        for (const P2 p : corners) places.push_back(spot(p));
        mesh.flat(places);
    };
    // The shaft leaves the lane in a curve, and the head points along its end.
    constexpr float back = -.21F, neck = .06F, over = .07F, half = .015F;
    const auto way = [&](float t) { return P2{mix(back, neck, t), over * t * t * t}; };
    const auto across = [&](float t) {
        return left_of(unit(P2{neck - back, 3 * over * t * t})) * half;
    };
    constexpr int steps = 8;
    for (int i = 0; i < steps; ++i) {
        const float a = static_cast<float>(i) / steps, b = static_cast<float>(i + 1) / steps;
        shape({way(a) - across(a), way(b) - across(b), way(b) + across(b), way(a) + across(a)});
    }
    const P2 ahead = unit(P2{neck - back, 3 * over}), side = left_of(ahead), base = way(1);
    const P2 tip = base + ahead * .13F, left = base - ahead * .03F + side * .055F,
             right = base - ahead * .03F - side * .055F;
    shape({base, tip, left}), shape({base, right, tip});
}

void guide(Work &work, const Road &road, const Guide &look) {
    Mesh &mesh = work.mesh();
    const float length = road.path.length();
    for (const auto &bend : bends(road, look.sharp)) {
        const float middle = (bend.from + bend.to) / 2;
        const float at = bend.from - look.before;
        // On a straight only: between two bends an arrow says nothing. Not on the grid either.
        bool straight = look.arrow >= 0 && !within(look.skip, at, length);
        for (const V &car : work.track.grid)
            straight = straight && studio::length(flat(car - road.on(at, 0))) > .7F;
        for (float s = at - .3F; s <= at + .3F; s += .1F)
            straight = straight && road.exists(s) && std::abs(road.path.at(s).bend) < look.sharp;
        if (straight) {
            const float turn = -static_cast<float>(bend.outside), half = road.path.at(at).width / 4;
            for (const float lane : {-half, half})
                lane_arrow(mesh, road, look.arrow, at, lane, turn, look.rise);
        }
        if (look.board < 0) continue;
        const float reach = std::max(.45F, (bend.to - bend.from) / 2);
        for (float s = middle - reach * .85F; s <= middle + reach * .85F; s += .5F) {
            // Never place roadside chevron posts on elevated bridge/viaduct decks
            // while keeping continuous lane lines painted across the deck.
            if (within(look.skip, s, length) || !road.exists(s) ||
                road.level.at(s, length) > .5F)
                continue;
            const float out = static_cast<float>(bend.outside) * (road.half(s, bend.outside) + .2F);
            const V foot = road.on(s, out);
            // On no road, and in front of none for the viewer.
            bool free = true;
            for (const float up : {.02F, .16F, .31F})
                for (float t = 0; free && t < 5; t += .1F) {
                    const V p = foot + V{0, 0, up} + Camera::direction() * t;
                    for (const auto &other : work.track.roads)
                        if (const auto near = other.path.nearest(flat(p), 2.F, &p.z);
                            near.distance < near.width / 2 + .05F && std::abs(near.z - p.z) < .06F)
                            free = false;
                }
            if (free)
                bend_signs(work, road, s, s, bend.outside, look.board, look.post, .2F, 1, 1.5F);
        }
    }
}

int chevron_board(Work &work, V color, V stripes) {
    return work.scene.add([=](const Hit &h, Look &l) {
        const float v = std::abs(h.t.y - .07F), at = fract((h.t.x + v) / .09F);
        l.color = at < .5F ? color : stripes, l.glow = l.color * .12F;
    });
}

void mark(Work &work, const Road &road, int post, const Marks &look) {
    const int paint = road_paint(work.scene, look.paint, look.wear, look.glow);
    lane(work, road,
         {.centre = look.centre ? paint : -1,
          .edge = look.edges ? paint : -1,
          .skip = look.skip,
          .rise = look.rise});
    guide(work, road,
          {.arrow = look.arrow ? road_paint(work.scene, *look.arrow, look.wear, look.glow) : paint,
           .board = look.boards ? chevron_board(work, look.board, look.stripes) : -1,
           .post = post,
           .sharp = look.sharp,
           .skip = look.skip,
           .rise = look.rise + .001F});
}

// ---- light ----------------------------------------------------------------------------

void sun(Scene &scene, float azimuth, float height, V color, V zenith, V horizon, float softness) {
    const float a = degrees(azimuth), h = degrees(height);
    scene.sky.sun = {std::cos(a) * std::cos(h), std::sin(a) * std::cos(h), std::sin(h)};
    scene.sky.sun_color = color, scene.sky.sun_size = softness;
    scene.sky.glow = [=](V d) { return mix(horizon, zenith, clamp01(d.z * 1.3F)); };
}
void lamp_post(Work &work, V foot, float yaw, int metal_, int bulb, V color, float strength,
               float height, float reach) {
    Mesh &mesh = work.mesh();
    const Frame f = place(foot, yaw);
    mesh.use(metal_);
    std::vector<V> p{f.at({0, 0, -.05F}), f.at({0, 0, height * .8F}),
                     f.at({.02F, 0, height * .93F}), f.at({.09F, 0, height}),
                     f.at({.24F, 0, height * 1.01F})};
    mesh.tube(p, .011F, 7);
    mesh.box(f.moved({.27F, 0, height}), {-.06F, -.025F, 0}, {.06F, .025F, .022F});
    mesh.use(bulb);
    mesh.box(f.moved({.27F, 0, height}), {-.05F, -.02F, -.008F}, {.05F, .02F, 0});
    Light light;
    light.p = f.at({.27F, 0, height - .05F}), light.color = color * strength, light.reach = reach,
    light.size = .03F;
    work.scene.lights.push_back(light);
}

bool near_side(const Road &road, P2 p) {
    const P2 away = flat(road.path.at(road.path.nearest(p).s).p) - p;
    return away.y - away.x > .2F; // the viewer looks along -x, +y
}
bool near_side(const Road &road, const Wall &wall, P2 p) {
    float z = 0, best = 1e9F;
    for (const V q : wall.points)
        if (const float d = length(flat(q) - p); d < best) best = d, z = q.z;
    const P2 away = flat(road.path.at(road.path.nearest(p, 3.F, &z).s).p) - p;
    return away.y - away.x > .2F;
}

std::vector<std::pair<int, Line3>> split(const Line3 &line, const std::function<int(P2)> &kind) {
    std::vector<std::pair<int, Line3>> parts;
    for (const V p : line.points) {
        const int now = kind(flat(p));
        if (parts.empty() || parts.back().first != now) {
            if (!parts.empty()) parts.back().second.points.push_back(p);
            parts.push_back({now, {}});
        }
        parts.back().second.points.push_back(p);
    }
    if (line.closed && parts.size() == 1)
        parts[0].second.closed = true;
    else if (line.closed && !line.points.empty())
        parts.back().second.points.push_back(line.points.front());
    return parts;
}

void neon(Work &work, const Line3 &line, V color, float strength, float radius, float step,
          float reach) {
    Mesh &mesh = work.mesh();
    mesh.use(work.scene.add(glowing(mix(color, V{1, 1, 1}, .25F), 3.2F, color * .3F)));
    if (line.points.size() > 1) mesh.tube(line.points, radius, 6, line.closed);
    if (strength <= 0) return;
    every(line, step, [&](const Frame &f, int) {
        Light light;
        light.p = f.at({0, 0, .03F}), light.color = color * strength, light.reach = reach,
        light.size = .04F;
        work.scene.lights.push_back(light);
    });
}

} // namespace studio

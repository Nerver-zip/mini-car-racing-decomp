#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// The road is the animal: a long-necked dinosaur, curled up as it was found.
// The race goes once along its spine, from the tip of the tail through the skull.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 16;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z, float width = 1.1F) {
        k.push_back(at_uv(u, v, z, width));
    };
    // The tail winds out of its own curl.
    put(-3.9F, 1.F, .1F, .95F), put(-4.7F, .55F, .1F, .95F), put(-6.F, 0.F, .1F, .95F),
        put(-7.4F, -.15F, .12F, .98F), put(-9.F, .3F, .16F, 1.F), put(-10.6F, 1.5F, .2F, 1.F),
        put(-11.F, 3.2F, .24F, 1.F), put(-10.F, 4.9F, .28F, 1.02F);
    put(-8.F, 5.9F, .34F, 1.04F), put(-6.2F, 6.15F, .5F, 1.06F), put(-5.45F, 6.15F, .66F, 1.06F),
        put(-4.9F, 6.1F, .3F, 1.12F), put(-3.8F, 6.F, .3F, 1.12F), put(-1.9F, 5.35F, .42F, 1.15F);
    // Hip, back and shoulder, with a hump for every few vertebrae.
    put(.2F, 4.2F, .62F, 1.2F), put(1.8F, 3.45F, .56F, 1.2F), put(3.4F, 3.F, .7F, 1.2F),
        put(5.F, 2.65F, .58F, 1.2F), put(6.6F, 2.3F, .7F, 1.2F), put(8.2F, 1.8F, .56F, 1.18F);
    // The neck bends back under the body.
    put(9.7F, 1.2F, .5F), put(11.1F, .1F, .42F), put(11.8F, -1.5F, .34F), put(11.3F, -3.2F, .26F),
        put(9.8F, -4.3F, .2F), put(7.8F, -4.6F, .16F), put(5.6F, -4.2F, .2F), put(3.6F, -3.4F, .3F),
        put(1.6F, -2.9F, .4F), put(-.4F, -3.1F, .36F);
    put(-2.4F, -4.F, .26F), put(-4.4F, -5.F, .18F), put(-6.6F, -5.5F, .16F), put(-8.8F, -5.2F, .2F),
        put(-10.6F, -4.6F, .24F), put(-12.2F, -4.3F, .26F, 1.14F), put(-13.5F, -4.2F, .26F, 1.18F),
        put(-15.4F, -4.15F, .26F, 1.2F);
    auto &road = t.road("spine", Path::smooth(k, false, .4F));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    road.gap.set(at(-5.42F, 6.15F), at(-4.72F, 6.1F), 1);
    t.start = at(-5.4F, .2F), t.finish = at(-13.3F, -4.2F);
    t.checkpoints = {at(-10.9F, 3.4F), at(-1.9F, 5.35F), at(5.F, 2.65F),
                     at(11.8F, -1.5F), at(3.6F, -3.4F),  at(-6.6F, -5.5F)};
    t.no_lines = {{at(-7.6F, 6.F), at(-3.6F, 6.F), 0, 0}};
    t.boosters(road, at(9.F, -4.5F), 0, 3), t.boosters(road, at(-1.4F, -3.5F), 0, 2);
    t.fall = [](P2) { return -1.F; };
}

// How far inside an outline a place lies; negative outside.
float inside(std::span<const P2> shape, P2 p) {
    float far = 1e9F;
    bool in = false;
    for (std::size_t i = 0, j = shape.size() - 1; i < shape.size(); j = i++) {
        const P2 a = shape[j], b = shape[i], d = b - a;
        const float t = clamp01(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / (d.x * d.x + d.y * d.y));
        far = std::min(far, length(p - a - d * t));
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)
            in = !in;
    }
    return in ? far : -far;
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 40, 46, {2.6F, 2.35F, 1.95F}, rgb(0x6f9fd8), rgb(0xc4c8b8), .02F);
    s.saturation = 1.F;
    const float hip = at(.2F, 4.2F), shoulder = at(8.2F, 1.8F), skull = at(-11.6F, -4.4F),
                whole = path.length();

    // ---- the dig: a floor of dark clay between steps up to the steppe
    const auto far = [&path](P2 p) { return path.nearest(p, 6.F).distance; };
    Land ground(
        t,
        [=](P2 p) {
            const P2 q = to_uv(p);
            float d = std::min(far(p), 6.F) + .5F * (fbm(p.x * .9F, p.y * .9F, 3, 2) - .5F);
            d = std::min(d, .62F * length(P2{(q.x + 12.8F) / 2.6F, (q.y + 2.6F) / 1.9F}) *
                                2.2F); // room for the skull
            const float n = fbm(p.x * .6F, p.y * .6F, 4, 3) - .5F;
            return .02F * noise(p.x * 9, p.y * 9, 4) + .2F * smooth(2.05F, 2.15F, d) +
                   .22F * smooth(2.75F, 2.85F, d) + smooth(2.8F, 3.4F, d) * (.1F + .5F * n);
        },
        .12F, .35F);
    ground.skip("spine", at(-6.6F, 6.12F), at(-4.4F, 6.05F));
    const auto turf = [=](P2 p) {
        const P2 q = to_uv(p);
        const float d =
            std::min(std::min(far(p), 6.F) + .5F * (fbm(p.x * .9F, p.y * .9F, 3, 2) - .5F),
                     .62F * length(P2{(q.x + 12.8F) / 2.6F, (q.y + 2.6F) / 1.9F}) * 2.2F);
        return smooth(2.76F, 2.9F, d);
    };
    const int soil = s.add([=](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.2F, p.y * 1.2F, 5, 5), fine = fbm(p.x * 22, p.y * 22, 4, 6),
                    top = turf(p), steep = smooth(.9F, .6F, h.n.z);
        V clay = mix(rgb(0x6b5444), rgb(0x4f4038), n) * (.7F + .55F * fine);
        clay = clay * (1 - .3F * smooth(.05F, .0F, cells(p.x * 2.3F, p.y * 2.3F, 7).edge()) *
                               smooth(.45F, .6F, fbm(p.x * .8F, p.y * .8F, 3, 8))); // dry cracks
        clay = mix(clay, rgb(0x9a7f62) * (.8F + .4F * fine),
                   .6F * smooth(.56F, .68F, fbm(p.x * .9F, p.y * .9F, 4, 9))); // swept sand
        const V grass = mix(mix(rgb(0x8f9a48), rgb(0xb9a65a), smooth(.35F, .65F, n)), rgb(0x6f8a45),
                            .6F * smooth(.5F, .7F, fbm(p.x * .5F, p.y * .5F, 3, 10))) *
                        (.65F + .6F * fine);
        const float layer = h.p.z * 9 + .3F * fbm(p.x * 2, p.y * 2, 3, 11);
        const V wall =
            mix(rgb(0x8a6a4a), rgb(0x5a4238), smooth(.3F, .7F, fract(layer))) * (.7F + .5F * fine);
        l.color = mix(mix(clay, grass, top), wall, steep);
        bump(l, h.p, .03F, .04F, [](V v) { return fbm(v * 10.F, 3, 12); });
    });
    ground.lay(m, soil, {-20, -20}, {20, 20}, .06F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 18.F && std::abs(q.y) < 12.5F;
    });

    // ---- bones
    const auto ivory = [&](V light, V dark) {
        return s.add([=](const Hit &h, Look &l) {
            const float n = fbm(h.p * 2.4F, 5, 21), fine = fbm(h.p * 24.F, 4, 22),
                        crack = std::abs(fbm(h.p * 4.6F, 5, 23) - .5F);
            l.color = mix(light, dark, smooth(.4F, .7F, n)) * (.78F + .35F * fine) *
                      (crack < .008F ? .5F : 1.F);
            l.color = mix(l.color, rgb(0x7a6048), .55F * smooth(.2F, -.5F, h.n.z)), l.shine = .15F,
            l.shine_size = 20;
        });
    };
    const int bone = ivory(rgb(0xddd0b0), rgb(0xb59a72)), old = ivory(rgb(0xc9b48a), rgb(0x94734f)),
              gum = s.add(plain(rgb(0x5a4a3c), .2F)),
              tooth = s.add(gloss(rgb(0x6a4a34), .08F, 1.F));
    const auto step_at = [=](float a) {
        return a < hip - 1 ? mix(.42F, .62F, clamp01(a / hip)) : a < shoulder ? .66F : .78F;
    }; // vertebrae grow, those of the neck are longest
    std::vector<float> joints{0};
    while (joints.back() < whole - .3F) joints.push_back(joints.back() + step_at(joints.back()));
    joints.push_back(whole + 1);
    const int spine = s.add([=](const Hit &h, Look &l) {
        const auto next = std::upper_bound(joints.begin(), joints.end(), h.t.x);
        const float b = *next, a = *(next - 1), x = (h.t.x - a) / (b - a),
                    side = h.t.y / (h.t.z / 2);
        const int id = static_cast<int>(next - joints.begin());
        const float fine = fbm(h.p.x * 24, h.p.y * 24, 4, 24), n = fbm(h.p.x * 2, h.p.y * 2, 4, 25),
                    waist = std::abs(side) - (1.F - .1F * std::sin(x * pi));
        V c = mix(rgb(0xd6c8a6), rgb(0xb9a27c), .55F * n + .45F * hash(id, 1, 26)) *
              (.76F + .34F * fine);
        const float joint = std::min(x, 1 - x) * (b - a) + .02F * std::cos(side * 5);
        c = c * (.32F + .68F * smooth(.012F, .05F, joint)); // the gap between two bodies
        c = mix(c, rgb(0x8f7452), .6F * smooth(.13F, .05F, joint)); // and their rims
        c = c *
            (1 - .2F * smooth(.05F, .0F,
                              std::abs(std::abs(side) - .33F))); // ridges to both sides of the arch
        c = mix(c, rgb(0xc2ae88) * (.8F + .4F * fine), .5F * smooth(.07F, .02F, std::abs(side)));
        c = mix(c, rgb(0x6b5444) * (.7F + .5F * fine),
                std::max(smooth(-.06F, .05F, waist),
                         .7F * smooth(.62F, .74F, fbm(h.p.x * 1.4F, h.p.y * 1.4F, 5, 27))));
        l.color = c * (std::abs(fbm(h.p.x * 4, h.p.y * 4, 5, 28) - .5F) < .006F ? .6F : 1.F);
        bump(l, h.p, .02F, .02F, [](V v) { return fbm(v.x * 13, v.y * 13, 3, 29); });
    });
    pave(m, road, spine, {.lift = 0, .thick = .14F});
    const auto shaft = [&](V a, V b, float thick, int look) { // a long bone with its two heads
        const V d = b - a, up{0, 0, 1}, n = unit(cross(d, up));
        const std::vector<V> line{a,
                                  mix(a, b, .12F),
                                  mix(a, b, .3F) + n * (thick * .2F),
                                  mix(a, b, .5F) + n * (thick * .3F),
                                  mix(a, b, .7F) + n * (thick * .2F),
                                  mix(a, b, .88F),
                                  b};
        const std::vector<float> size{thick * 1.35F, thick * 1.2F,  thick * .8F, thick * .7F,
                                      thick * .78F,  thick * 1.15F, thick * 1.3F};
        m.use(look).tube(line, size, 14);
        for (const V &e : {a, b})
            for (const float side : {-1.F, 1.F})
                m.blob(place(e + n * (side * thick * .62F)), thick * .98F, 12,
                       [](V q) { return .12F * (fbm(q * 2.F, 3, 30) - .5F); });
    };
    const auto low = [&](P2 p, float up) { return lift(p, ground.at(p) + up); };

    // Every vertebra has its arches and wings, the rail of this road.
    for (std::size_t i = 0; i + 1 < joints.size(); ++i) {
        const float a = (joints[i] + std::min(joints[i + 1], whole)) / 2;
        if (!road.exists(a) || a > whole - .1F) continue;
        const float size = a < hip ? mix(.55F, 1.F, a / hip) : 1.F, half = path.at(a).width / 2,
                    long_ = (joints[i + 1] - joints[i]) / 2;
        for (const float side : {-1.F, 1.F}) {
            const V root = road.on(a, side * (half + .05F), -.02F), way = path.at(a).frame().x,
                    out = unit(road.on(a, side * 2, 0) - road.on(a, 0, 0));
            m.use(bone).blob(
                Frame{root + V{0, 0, .035F}, way, out, {0, 0, 1}}.sized(
                    V{long_ * .78F, .085F, .085F * (.8F + .3F * size)}),
                1.F, 10, [&](V q) {
                    return .16F * (fbm(q * 2.F + V{static_cast<float>(i), side, 0}, 3, 31) - .5F);
                });
            if (a > skull - .4F || (a > hip + .9F && a < shoulder - .2F)) continue;
            const float reach = (a > shoulder ? .34F : .44F) * size * r(.85F, 1.1F);
            const V tip = root + out * reach - way * (a > shoulder ? -.3F : .16F) + V{0, 0, -.04F};
            m.tube(std::vector<V>{root, mix(root, tip, .5F) + V{0, 0, .035F}, tip},
                   std::vector<float>{.075F * size, .05F * size, .035F * size}, 9);
        }
    }
    // Ribs spread to both sides over the dig.
    for (float a = hip + 1.25F, i = 0; a < shoulder - .1F; a += .66F, ++i) {
        const float part = (a - hip) / (shoulder - hip),
                    reach = 2.15F * std::sin(pi * (.16F + .74F * part)) * r(.94F, 1.05F);
        for (const float side : {-1.F, 1.F}) {
            const V root = road.on(a, side * (path.at(a).width / 2 + .06F), 0),
                    way = path.at(a).frame().x,
                    out = unit(road.on(a, side * 2, 0) - road.on(a, 0, 0));
            std::vector<V> line;
            std::vector<float> thick;
            for (int k = 0; k <= 12; ++k) {
                const float x = static_cast<float>(k) / 12;
                V p = root + out * (reach * std::sin(x * 1.5F)) - way * (reach * .55F * x * x);
                p.z = std::max(ground.at(flat(p)) + .05F,
                               mix(root.z + .02F + .16F * std::sin(x * 2.6F),
                                   ground.at(flat(p)) + .05F, smooth(.25F, .85F, x)));
                line.push_back(p), thick.push_back(mix(.085F, .045F, x));
            }
            m.use(static_cast<int>(i + side) % 5 == 0 ? old : bone).tube(line, thick, 11),
                m.ball(place(line.back()), .05F, 9);
        }
    }
    // Pelvis, legs and feet on both sides, shoulder blades and arms.
    const auto foot = [&](P2 c, float yaw, float size) {
        for (int i = 0; i < 5; ++i) {
            const float turn = yaw + (static_cast<float>(i) - 2) * .3F;
            P2 p = c;
            for (int k = 0; k < 4; ++k) {
                const P2 q = p + polar(turn, size * (.2F - .03F * static_cast<float>(k)));
                if (k < 3)
                    m.use(bone).rod(low(p, .05F), low(q, .045F),
                                    size * (.06F - .008F * static_cast<float>(k)), 8),
                        m.ball(place(low(q, .05F)), size * .062F, 8);
                else
                    m.use(old).tube(
                        std::vector<V>{low(p, .05F), low(mix(p, q, .6F), .1F), low(q, .03F)},
                        std::vector<float>{size * .05F, size * .04F, .006F}, 7);
                p = q;
            }
        }
    };
    struct Limb {
        P2 a, b, c;
        float thick, turn, size;
    };
    for (const Limb &l : {Limb{{.1F, 3.15F}, {-1.35F, 1.5F}, {.3F, -.35F}, .16F, -1.2F, 1.15F},
                          {{.8F, 5.15F}, {2.4F, 6.35F}, {4.5F, 6.25F}, .16F, .0F, 1.1F},
                          {{8.3F, .75F}, {6.5F, -.5F}, {7.9F, -1.95F}, .13F, -.7F, .95F},
                          {{8.7F, 2.85F}, {10.4F, 4.1F}, {12.3F, 3.6F}, .13F, -.5F, .95F}}) {
        const P2 a = uv(l.a.x, l.a.y), b = uv(l.b.x, l.b.y), c = uv(l.c.x, l.c.y),
                 side = left_of(unit(c - b)) * (l.thick * .85F);
        shaft(low(a, l.thick * 1.1F), low(b, l.thick), l.thick, bone),
            shaft(low(b + (c - b) * .1F + side, l.thick * .7F), low(c + side * .7F, l.thick * .6F),
                  l.thick * .62F, bone),
            shaft(low(b + (c - b) * .12F - side * 1.2F, l.thick * .5F),
                  low(c - side, l.thick * .5F), l.thick * .42F, old);
        for (int i = 0; i < 4; ++i)
            m.use(bone).blob(
                place(low(c + polar(uv_yaw + l.turn + static_cast<float>(i) * 1.6F, .1F), .05F)),
                .08F, 9, [&](V q) { return .2F * (fbm(q * 2.F, 3, 32) - .5F); });
        foot(c + polar(uv_yaw + l.turn, .16F), uv_yaw + l.turn, l.size);
    }
    for (const float side : {-1.F, 1.F}) {
        const auto h = path.at(hip), g = path.at(shoulder);
        for (const float end : {-1.F, 1.F})
            m.use(bone).blob(Frame{h.beside(side * .82F, .0F) + h.frame().x * (end * .34F),
                                   h.frame().x,
                                   h.frame().y,
                                   {0, 0, 1}}
                                 .sized(V{.46F, .24F, .13F}),
                             1.F, 16, [&](V q) { return .16F * (fbm(q * 2.F, 4, 33) - .5F); });
        const V a = g.beside(side * .74F, .08F) - g.frame().x * .95F,
                b = g.beside(side * .84F, .02F) + g.frame().x * .35F;
        m.tube(std::vector<V>{a, mix(a, b, .35F), mix(a, b, .7F), b},
               std::vector<float>{.2F, .1F, .13F, .21F}, 12);
    }
    // The skull lies on its side beyond the road; the lower jaw on the near side.
    {
        const auto place_ = [&](float x, float y, float z) {
            const float c = std::cos(.95F), e = std::sin(.95F);
            return lift(uv(-11.65F - x, -3.36F + y * c - z * e), .1F + y * e + z * c);
        }; // propped up
        const std::vector<P2> rim{{-.15F, .12F}, {-.35F, .6F},   {-.1F, 1.25F}, {.45F, 1.78F},
                                  {1.1F, 1.98F}, {1.65F, 1.86F}, {2.2F, 1.62F}, {2.8F, 1.2F},
                                  {3.2F, .7F},   {3.25F, .3F},   {3.05F, .06F}, {2.3F, .0F},
                                  {1.4F, .04F},  {.6F, .1F}};
        struct Hole {
            P2 c, r;
        };
        static const std::array<Hole, 5> holes{
            Hole{{.98F, 1.24F}, {.36F, .36F}}, Hole{{2.0F, 1.18F}, {.34F, .26F}},
            Hole{{1.56F, .62F}, {.23F, .15F}}, Hole{{.24F, .98F}, {.17F, .33F}},
            Hole{{2.55F, .62F}, {.12F, .08F}}};
        const auto dome = [&](P2 q) { return .52F * std::sqrt(clamp01(inside(rim, q) / .85F)); };
        const int plate = s.add(s.material(bone).paint);
        s.material(plate).hole = [rim](V, V q) {
            const P2 p{q.x, q.y};
            if (inside(rim, p) < 0) return true;
            for (const auto &h : holes)
                if (length(P2{(p.x - h.c.x) / h.r.x, (p.y - h.c.y) / h.r.y}) < 1) return true;
            return false;
        };
        constexpr int nx = 74, ny = 44;
        std::vector<std::uint32_t> grid;
        for (int j = 0; j <= ny; ++j)
            for (int i = 0; i <= nx; ++i) {
                const P2 q{-.4F + 3.7F * static_cast<float>(i) / nx,
                           -.02F + 2.04F * static_cast<float>(j) / ny};
                const auto z = [&](float x, float y) {
                    return dome({x, y}) + .05F * fbm(x * 2, y * 2, 3, 34);
                };
                const V a = place_(q.x, q.y, z(q.x, q.y)),
                        dx = place_(q.x + .03F, q.y, z(q.x + .03F, q.y)) - a,
                        dy = place_(q.x, q.y + .03F, z(q.x, q.y + .03F)) - a;
                V n = unit(cross(dx, dy));
                if (dot(n, Camera::direction()) > 0) n = n * -1.F;
                grid.push_back(m.use(plate).vertex(a, n, {q.x, q.y, 0}));
            }
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const auto k = static_cast<std::size_t>(j * (nx + 1) + i);
                m.quad(grid[k + 1], grid[k], grid[k + nx + 1], grid[k + nx + 2]);
            }
        std::vector<V> line;
        for (const P2 &q : rim) line.push_back(place_(q.x, q.y, .03F));
        m.use(bone).tube(line, .1F, 10, true);
        for (const auto &h : holes) {
            std::vector<V> ring;
            for (int i = 0; i < 22; ++i) {
                const P2 d = polar(static_cast<float>(i) * 2 * pi / 22),
                         q{h.c.x + d.x * h.r.x, h.c.y + d.y * h.r.y};
                ring.push_back(place_(q.x, q.y, dome(q) + .01F));
            }
            m.use(old).tube(ring, .05F, 8, true);
            m.use(gum).ball(Frame{place_(h.c.x, h.c.y, -.12F)}.sized(V{1, 1, 1}),
                            std::min(h.r.x, h.r.y) * .8F, 14);
        }
        for (int i = 0; i < 13; ++i) {
            const float x = .95F + .175F * static_cast<float>(i),
                        long_ = .2F + .06F * std::sin(static_cast<float>(i) * 1.7F);
            m.use(tooth).tube(std::vector<V>{place_(x, .06F, .1F), place_(x + .02F, -.08F, .12F),
                                             place_(x - .01F, -long_, .05F)},
                              std::vector<float>{.055F, .05F, .008F}, 9);
        }
        const auto jaw = [&](float x, float y, float z) {
            return lift(uv(-11.65F - x, -5.02F - y), .08F + z);
        };
        m.use(bone).tube(std::vector<V>{jaw(-.45F, -.02F, .1F), jaw(-.1F, .3F, .1F),
                                        jaw(.7F, .34F, .1F), jaw(1.7F, .24F, .1F),
                                        jaw(2.6F, .14F, .1F), jaw(3.2F, .06F, .12F)},
                         std::vector<float>{.13F, .24F, .2F, .15F, .14F, .15F}, 14);
        m.blob(place(jaw(-.45F, -.02F, .12F)), .19F, 14,
               [](V q) { return .2F * (fbm(q * 2.F, 3, 35) - .5F); });
        for (int i = 0; i < 12; ++i) {
            const float x = 1.2F + .165F * static_cast<float>(i);
            m.use(tooth).tube(std::vector<V>{jaw(x, .12F, .14F), jaw(x + .01F, -.02F, .2F),
                                             jaw(x - .01F, -.1F, .3F)},
                              std::vector<float>{.05F, .045F, .008F}, 9);
        }
    }
    // A young one sleeps inside the curl of the tail.
    {
        const P2 c = uv(-7.9F, 2.55F);
        std::vector<V> line;
        std::vector<float> size;
        for (int i = 0; i <= 46; ++i) {
            const float a = static_cast<float>(i) / 46, turn = -1.F + a * 6.2F,
                        d = mix(.22F, 1.0F, std::sin(a * 2.7F) * .55F + .45F * a);
            const P2 p = c + uv(d * 1.05F * std::cos(turn), d * .95F * std::sin(turn));
            line.push_back(low(p, .05F)), size.push_back(.03F + .035F * std::sin(a * pi));
        }
        for (std::size_t i = 0; i < line.size(); ++i)
            m.use(bone).blob(place(line[i]), size[i], 8, [&](V q) {
                return .25F * (fbm(q * 2.F + V{static_cast<float>(i), 0, 0}, 3, 36) - .5F);
            });
        for (std::size_t i = 14; i < 28; ++i)
            for (const float side : {-1.F, 1.F}) {
                const V d = unit(line[i + 1] - line[i]), n{-d.y * side, d.x * side, 0};
                m.tube(std::vector<V>{line[i], line[i] + n * .14F + V{0, 0, .03F},
                                      line[i] + n * .27F - d * .1F - V{0, 0, .02F}},
                       std::vector<float>{.018F, .016F, .01F}, 6);
            }
        const V head = line.back() + (line.back() - line[line.size() - 3]) * .9F;
        m.blob(Frame{head}.sized(V{1.5F, 1.F, .8F}), .12F, 14,
               [](V q) { return .2F * (fbm(q * 2.F, 3, 37) - .5F); }),
            m.use(gum).ball(place(head + V{.0F, -.05F, .075F}), .035F, 10);
        const int egg = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0xb9b096), rgb(0x8a8a74), fbm(h.p * 9.F, 4, 38)) *
                      (.8F + .3F * noise(h.p * 60.F, 39));
        });
        for (int i = 0; i < 9; ++i) {
            const P2 p =
                c + uv(-.12F, -.08F) + polar(static_cast<float>(i) * .9F, i < 3 ? .1F : .24F);
            m.use(egg).ball(Frame{low(p, .05F)}.sized(V{1.25F, 1, 1}), .072F, 12);
        }
    }

    // ---- the people who dig: strings, tents, tables, plaster, ladders, vehicles
    const int cord = s.add(plain(rgb(0xe6e2d2), .05F)), peg = s.add(plain(rgb(0xc9622f), .1F)),
              wood = s.add(planks(rgb(0x9a7850), .06F, .8F)),
              canvas = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xbdb48a) * (.8F + .3F * fbm(h.p * 6.F, 4, 41)),
                  l.through = V{.12F, .11F, .08F};
              }),
              blue = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0x3f78a8) * (.8F + .35F * fbm(h.p * 7.F, 4, 42)),
                  l.through = V{.05F, .1F, .15F};
              }),
              plaster = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xd9d6cc) * (.75F + .3F * fbm(h.p * 8.F, 4, 43));
              }),
              steel = s.add(plain(rgb(0x8a9096), .15F)), dark = s.add(plain(rgb(0x2a2a2c), .2F)),
              red = s.add(plain(rgb(0xb8402c), .12F)),
              olive = s.add(gloss(rgb(0x6a7348), .05F, .5F)),
              white = s.add(gloss(rgb(0xd0cfc6), .05F, .5F));
    const auto open = [&](P2 p, float need) { return ground.gap(p) > need; };
    const auto bones_near = [&](P2 p, float reach) { // where hand-set bones lie
        const P2 q = to_uv(p);
        if (q.x < -10.9F && q.x > -15.4F && q.y > -5.9F && q.y < -1.1F) return true;
        if (length(q - P2{-7.9F, 2.55F}) < 1.5F) return true;
        for (const auto &[a, b] : {std::pair{P2{.1F, 3.1F}, P2{-1.35F, 1.5F}},
                                   {P2{-1.35F, 1.5F}, P2{.9F, -1.3F}},
                                   {P2{.8F, 5.1F}, P2{2.4F, 6.35F}},
                                   {P2{2.4F, 6.35F}, P2{5.6F, 6.25F}},
                                   {P2{8.3F, .7F}, P2{6.5F, -.5F}},
                                   {P2{6.5F, -.5F}, P2{8.5F, -2.6F}},
                                   {P2{8.7F, 2.8F}, P2{10.4F, 4.1F}},
                                   {P2{10.4F, 4.1F}, P2{13.1F, 3.2F}}}) {
            const P2 d = b - a;
            const float x =
                clamp01(((q.x - a.x) * d.x + (q.y - a.y) * d.y) / (d.x * d.x + d.y * d.y));
            if (length(q - a - d * x) < reach) return true;
        }
        const auto n = path.nearest(p, 4.F);
        return n.s > hip && n.s < shoulder + .3F && n.distance < 2.9F;
    };
    for (int pass = 0; pass < 2; ++pass)
        for (int i = -13; i <= 13; ++i) {
            V last{};
            bool had = false;
            for (int j = -26; j <= 26; ++j) {
                const float a = static_cast<float>(i) * 1.15F, b = static_cast<float>(j) * .575F;
                const P2 p = pass ? uv(b, a) : uv(a, b);
                const bool good = open(p, .2F) && turf(p) < .02F && std::abs(to_uv(p).x) < 15 &&
                                  std::abs(to_uv(p).y) < 9 && !bones_near(p, .3F);
                const V here = lift(p, ground.at(p) + .1F);
                if (good && had) m.use(cord).rod(last, here, .0055F, 4);
                if (good && j % 2 == 0)
                    m.use(peg).rod(here - V{0, 0, .12F}, here + V{0, 0, .025F}, .013F, 5);
                last = here, had = good;
            }
        }
    std::vector<P2> used;
    const auto free = [&](P2 p, float need, float apart) {
        if (!open(p, need) || bones_near(p, .45F + need * .5F)) return false;
        for (const P2 &q : used)
            if (length(p - q) < apart) return false;
        return true;
    };
    const auto tent = [&](const Frame &f, int cloth) {
        const float x = .5F, y = .36F, h = .3F, top = .52F;
        for (const float side : {-1.F, 1.F}) {
            m.use(cloth).flat({f.at({-x, side * y, h}), f.at({x, side * y, h}), f.at({x, 0, top}),
                               f.at({-x, 0, top})});
            if (side > 0)
                m.flat({f.at({-x, y, 0}), f.at({x, y, 0}), f.at({x, y, h}), f.at({-x, y, h})});
            for (const float e : {-x, x})
                m.use(steel).rod(f.at({e, side * y, 0}), f.at({e, side * y, h}), .011F, 5),
                    m.use(cord).rod(f.at({e, side * y, h}), f.at({e * 1.35F, side * y * 1.4F, 0}),
                                    .004F, 4);
        }
        for (const float e : {-x, x})
            m.use(cloth).flat({f.at({e, -y, h}), f.at({e, y, h}), f.at({e, 0, top})}),
                m.use(steel).rod(f.at({e, 0, 0}), f.at({e, 0, top}), .011F, 5);
        m.use(wood).box(f, {-.36F, -.1F, .13F}, {.36F, .12F, .15F});
        for (int i = 0; i < 8; ++i)
            m.use(i % 3 ? bone : plaster)
                .blob(place(f.at({r(-.32F, .32F), r(-.07F, .09F), .165F})), r(.018F, .04F), 7,
                      [](V q) { return .3F * (fbm(q * 2.F, 2, 44) - .5F); });
        for (const float e : {-.33F, .33F})
            for (const float g : {-.08F, .1F})
                m.use(steel).rod(f.at({e, g, 0}), f.at({e, g, .13F}), .008F, 4);
    };
    const Folk people = folk(w);
    const CarParts parts = car_parts(w);
    const auto crew = [&](P2 p, int n) {
        for (int i = 0; i < n; ++i) {
            const P2 q = p + polar(r(0, 6.3F), r(.12F, .4F));
            if (open(q, .1F))
                person(m, ground.frame(q, r(0, 6.3F)), people, r, false, r(.85F, 1.F));
        }
    };
    scatter(
        r, 9000, {-15, -15}, {15, 15}, 3.5F,
        [&](P2 p) {
            return free(p, .62F, 1.3F) && ground.room(p) > .6F && std::abs(to_uv(p).x) < 14.5F &&
                   std::abs(to_uv(p).y) < 9;
        },
        [&](P2 p) {
            used.push_back(p),
                tent(ground.frame(p, uv_yaw + r(-.4F, .4F)), r.chance(.5F) ? canvas : blue),
                crew(p + uv(.1F, -.55F), 2);
        });
    scatter(
        r, 14000, {-15, -15}, {15, 15}, 1.F,
        [&](P2 p) {
            return free(p, .34F, .95F) && ground.room(p) > .34F && std::abs(to_uv(p).x) < 15 &&
                   std::abs(to_uv(p).y) < 9.5F;
        },
        [&](P2 p) {
            used.push_back(p);
            const Frame f = ground.frame(p, r(0, 6.3F));
            const bool grass = turf(p) > .5F;
            switch (const int kind = r.pick(grass ? 9 : 11); kind == 4 && r.chance(.5F) ? 1
                                                             : kind > 6                 ? kind - 7
                                                                                        : kind) {
            case 0:
                vehicle(m, f, r.chance(.6F) ? Vehicle::pickup : Vehicle::van,
                        r.chance(.5F) ? olive : white, parts, 1.05F);
                break;
            case 1:
                for (int i = 0; i < 50; ++i) {
                    const float d = r(0, .36F), k = r(.03F, .07F);
                    const P2 q = p + polar(r(0, 6.3F), d);
                    boulder(m.use(soil), lift(q, ground.at(q) + .24F * std::max(0.F, 1 - d / .36F)),
                            {k, k, k * .8F}, r, 6);
                }
                crew(p + polar(1, .4F), 1);
                break; // sieved earth
            case 2:
                for (int i = 0; i < 4; ++i) {
                    const Frame g =
                        ground.frame(p + polar(static_cast<float>(i) * 1.7F, .2F), r(0, 6));
                    m.use(plaster).blob(
                        g.sized(V{1.5F, 1, .8F}), r(.09F, .14F), 12,
                        [&](V q) {
                            return .3F *
                                   (fbm(q * 1.6F + V{static_cast<float>(i), 0, 0}, 3, 45) - .5F);
                        }),
                        m.use(peg).box(g, {-.015F, -.13F, .0F}, {.015F, .13F, .105F});
                }
                break; // bones in plaster
            case 3:
                for (int i = 0; i < 5; ++i)
                    crate(m,
                          ground.frame(p + polar(static_cast<float>(i) * 1.3F, .17F), r(0, 1.5F)),
                          r(.1F, .16F), wood, steel);
                break;
            case 4: { // a frame for photographs from above
                const float high = std::min(.85F, ground.room(p) - .1F);
                for (const float x : {-.18F, .18F})
                    for (const float y : {-.12F, .12F})
                        m.use(steel).rod(f.at({x, y, 0}), f.at({x, y, high}), .011F, 5);
                for (float z = high / 3; z < high + .01F; z += high / 3) {
                    m.use(wood).box(f, {-.19F, -.13F, z - .01F}, {.19F, .13F, z});
                    m.use(steel).rod(f.at({-.18F, -.12F, z - high / 3}), f.at({.18F, -.12F, z}),
                                     .008F, 4);
                }
                person(m, place(f.at({0, 0, high}), r(0, 6)), people, r, true, .85F);
            } break;
            default: // hollows with small finds and those who brush them
                for (int i = 0; i < 9; ++i) {
                    const P2 q = p + polar(r(0, 6.3F), r(.05F, .34F));
                    const float k = r(.08F, .2F);
                    const P2 d = polar(r(0, 6.3F), k);
                    if (open(q, .12F))
                        m.use(i % 2 ? bone : old)
                            .tube(
                                std::vector<V>{low(q - d, .015F), low(q, .03F), low(q + d, .015F)},
                                std::vector<float>{.03F, .016F, .027F}, 7);
                }
                crew(p, 3),
                    m.use(red).lathe(ground.frame(p + polar(2, .3F)),
                                     {{.03F, 0}, {.045F, .08F}, {.04F, .08F}, {.028F, .01F}}, 10);
            }
        });
    // Steppe: grass, sage, flowers, stones.
    const int gold = s.add(leaves(rgb(0xb9a558), rgb(0x9a9a4a), .3F)),
              sage = s.add(leaves(rgb(0x7f9a7a), rgb(0x5f7f5f), .25F)),
              bloom = s.add(plain(rgb(0xc05a9a), .2F)), yellow = s.add(plain(rgb(0xe0bc3a), .15F)),
              stone = s.add(rock(rgb(0xa89a84), rgb(0x6a6058), 3.F));
    scatter(
        r, 60000, {-17, -17}, {17, 17}, .13F,
        [&](P2 p) {
            return turf(p) > .7F && open(p, .15F) && ground.room(p) > .1F &&
                   fbm(p.x * 1.1F, p.y * 1.1F, 3, 46) > .4F;
        },
        [&](P2 p) {
            const V foot_ = lift(p, ground.at(p));
            const float high = std::min(ground.room(p), r(.08F, .2F));
            m.use(gold), tuft(m, foot_, 12, high, r, .05F);
            if (r.chance(.12F))
                for (int i = 0; i < 4; ++i)
                    m.use(noise(p.x * .7F, p.y * .7F, 47) > .5F ? bloom : yellow)
                        .ball(place(foot_ + V{r(-.07F, .07F), r(-.07F, .07F), high * r(.7F, 1.F)}),
                              .017F, 6);
        });
    scatter(
        r, 5000, {-17, -17}, {17, 17}, .6F,
        [&](P2 p) {
            return turf(p) > .8F && free(p, .3F, .4F) && ground.room(p) > .22F &&
                   fbm(p.x * .8F, p.y * .8F, 3, 48) > .45F;
        },
        [&](P2 p) {
            const float k = std::min(ground.room(p) * .45F, r(.12F, .24F));
            foliage(m, lift(p, ground.at(p) + k * .7F), {k * 1.2F, k * 1.2F, k * .8F}, sage, .035F,
                    r);
        });
    scatter(
        r, 5000, {-17, -17}, {17, 17}, .3F,
        [&](P2 p) {
            return open(p, .15F) && !bones_near(p, .3F) && ground.room(p) > .1F &&
                   fbm(p.x * 1.3F, p.y * 1.3F, 3, 49) > .55F;
        },
        [&](P2 p) {
            const float k = std::min(ground.room(p) * .5F, r(.03F, .11F));
            boulder(m.use(stone), lift(p, ground.at(p)), {k * 1.3F, k, k * .8F}, r, 7);
        });

    start_gantry(w, {.post = steel, .board = blue, .checks = checker(w), .lamp = dark});
    start_marks(w, cord, checker(w)), finish_line(w, cord, checker(w));
    paint_records(w);
}

const Register add{
    {17, "fossil", "Fossil Run", "Dinosaur dig on the steppe",
     "One sprint along the spine of a giant: out of the curled tail, over the ribs, back down the "
     "long neck and out between the teeth.",
     3,
     "a sprint with two ends, a jump at the broken tail, humps over the back, an ever faster neck",
     layout, dress}};

} // namespace
} // namespace studio

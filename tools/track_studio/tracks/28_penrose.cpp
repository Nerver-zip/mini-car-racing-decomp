#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A palace whose roof walk climbs all the way round and ends where it began.
// In the world its end lies far nearer to the viewer and higher than its
// start, by a vector along the view, so both are one place on the picture. A
// seam moves the car from one to the other.
constexpr float climb = 3.F, walk = 1.12F;
const V back = Camera::direction() * (climb / -Camera::direction().z); // from the end to the start

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 17, t.laps = 2;
    // Steps along the axes; together they lead to the start less `back`.
    const float a = -back.x;
    std::vector<Knot> knots{{1.2F - 5.6F, 5.4F, 0, walk, 0}};
    const auto go = [&](float dx, float dy, float r = .85F) {
        knots.push_back({knots.back().x + dx, knots.back().y + dy, 0, walk, r});
    };
    go(-3.6F, 0); // rest of the back side
    go(0, -4.2F), go(-2.3F, 0), go(0, -4.4F), go(2.3F, 0); // left side with a balcony
    go(0, -(a - 4.2F - 4.4F + 7.F));
    go(4.3F, 0), go(0, -2.2F), go(4.6F, 0), go(0, 2.2F); // front side with another
    go(a - 8.9F + 7.F, 0);
    go(0, 2.4F), go(-2.3F, 0), go(0, 2.3F), go(2.3F, 0), go(0, 2.3F); // right side steps inward
    go(-3.4F - .15F, 0);
    // Level at the corners, flights of steps between them.
    const Path flat_ = Path::corners(knots, false, 0);
    const float seam = flat_.length() - .15F, step = .04F;
    std::vector<float> rise{0};
    for (float s = step; s <= flat_.length() + step; s += step) {
        float level = 0;
        for (float d = -.3F; d <= .31F; d += .1F)
            level =
                std::max(level, std::abs(flat_.at(std::clamp(s + d, 0.F, flat_.length())).bend));
        rise.push_back(rise.back() + (level > .2F ? 0.F : 1.F));
    }
    for (int pass = 0; pass < 2; ++pass) // soft edges
        for (std::size_t i = 4; i + 4 < rise.size(); ++i)
            rise[i] = (rise[i - 4] + rise[i - 2] + rise[i] + rise[i + 2] + rise[i + 4]) / 5;
    const auto height = [&](float s) {
        const float at = s / step;
        const auto i = std::min(static_cast<std::size_t>(at), rise.size() - 2);
        return mix(rise[i], rise[i + 1], at - static_cast<float>(i));
    };
    std::vector<Knot> dense;
    for (float s = 0; s <= flat_.length(); s += step) {
        const auto at = flat_.at(s);
        dense.push_back(
            {at.p.x, at.p.y, climb * (height(s) - rise[0]) / (height(seam) - rise[0]), walk, 0});
    }
    auto &road = t.road("walk", Path::points(dense, false));
    t.joined = true, t.joint = road.path.where(flat(flat_.at(seam).p));
    const auto end = road.path.at(t.joint);
    const V off = road.path.at(0).p - (end.p + back);
    if (length(off) > .03F)
        throw std::runtime_error("the ends do not meet, by " + std::to_string(off.x) + " " +
                                 std::to_string(off.y) + " " + std::to_string(off.z));
    // Crossed from right to left when seen from a towards b.
    const V left = end.beside(1.2F), right = end.beside(-1.2F);
    t.seams.push_back({flat(left), flat(right), road.path.at(0).p - end.p, end.p.z});
    road.open_ends = true;
    t.start = 14.F;
    t.checkpoints = {24.F, 34.F, 44.F, 5.F + t.joint};
    t.fall = [](P2) { return -1.5F; };
}

// The air between the towers, by place on the picture.
V mist(float u, float up) {
    const V low = rgb(0x6f6aa8), middle = rgb(0xe3a6a8), high = rgb(0x7f86c6);
    const V sky =
        up < 1.F ? mix(low, middle, smooth(-11, 1, up)) : mix(middle, high, smooth(1, 14, up));
    const float puff = fbm(u * .23F, up * .33F, 5, 12),
                lit = fbm(u * .23F + .05F, up * .33F - .06F, 5, 12);
    return mix(sky, mix(rgb(0xc48fb4), rgb(0xf5d3bd), clamp01(.5F + (puff - lit) * 7)),
               .75F * smooth(.46F, .7F, puff));
}
V mist(V p) {
    const P2 q = to_uv(flat(p));
    return mist(q.x, q.y + p.z * Camera::up / (Camera::down * std::sqrt(2.F)));
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const float end = t.joint;
    sun(s, 36, 40, {2.75F, 2.15F, 1.6F}, rgb(0x8f86cc), rgb(0xeebfae), .025F);
    s.saturation = 1.12F, s.bloom = .22F, s.bloom_from = 1.F;
    w.shadow_color = 0x40304A;
    s.backdrop = [](P2 pixel, const Camera &camera) {
        const P2 q = to_uv(flat(camera.on_ground(pixel)));
        return mist(q.x, q.y);
    };
    // How deep a place lies below the walk decides how much air is before it, so
    // that both ends of the walk look the same.
    s.air = [&path](V p, V color) {
        const auto near = path.nearest(flat(p), 2.4F, nullptr);
        const float deep = near.distance > 1e8F ? 0.F : near.z - p.z;
        return mix(color, mist(p), smooth(.75F, 2.75F, deep));
    };

    const int floor_ = s.add([&path](const Hit &h, Look &l) {
        const float side = std::abs(h.t.y), climb_ = path.at(h.t.x).climb;
        const float fine = fbm(h.p.x * 14, h.p.y * 14, 3, 3),
                    worn = fbm(h.p.x * 1.1F, h.p.y * 1.1F, 3, 5);
        if (side > walk / 2 - .1F) {
            l.color = rgb(0xcdb48f) * (.8F + .3F * fine);
            if (side < walk / 2 - .085F || to_line(h.t.x, .3F) < .006F) l.color = l.color * .55F;
        } else if (climb_ > .04F) { // steps
            const float at = fract(h.t.x / .2F);
            l.color = mix(rgb(0xb5604c), rgb(0xc97a5c),
                          hash(static_cast<int>(std::floor(h.t.x / .2F)), 4)) *
                      (.82F + .3F * fine);
            l.color = l.color * (at < .1F ? 1.35F : at > .86F ? .52F : 1.F - .12F * at);
            if (side < .012F) l.color = rgb(0xe8c987);
        } else { // landings: stars of blue and cream
            const float k = .28F, x = fract(h.t.x / k) - .5F, y = fract(h.t.y / k + .5F) - .5F;
            const float star =
                std::min(std::max(std::abs(x), std::abs(y)), (std::abs(x) + std::abs(y)) * .72F);
            l.color = (star < .24F  ? rgb(0x2f6f8f)
                       : star < .3F ? rgb(0xe7d9b6)
                                    : rgb(0xb5604c)) *
                      (.82F + .3F * fine);
            if (star < .09F) l.color = rgb(0xe2b24c);
        }
        l.color = l.color * (.85F + .3F * worn);
        l.shine = .15F;
    });
    pave(m, road, floor_, {.to = end});

    // Walls in courses that stay level while the walk climbs along them.
    const auto courses = [](const Hit &h, Look &l, V light) {
        const float row = std::floor(h.p.z / .125F), in = fract(h.p.z / .125F),
                    joint = fract(h.t.x / .34F + .5F * std::fmod(std::abs(row), 2.F));
        l.color = light *
                  (.86F + .2F * hash(static_cast<int>(row + 64) % 24,
                                     static_cast<int>(std::floor(
                                         h.t.x / .34F + .5F * std::fmod(std::abs(row), 2.F))),
                                     7)) *
                  (.88F + .2F * fbm(h.t.x * 6, h.p.z * 6, 3, 9));
        if (in < .07F || joint < .025F) l.color = l.color * .72F;
    };
    // Bays with arches on straight parts, in two rows.
    constexpr float bay = .92F;
    std::vector<float> bays;
    for (float a = .55F; a < end - .5F; a += .02F) {
        bool straight = bays.empty() || a - bays.back() >= bay;
        for (float d = -.5F; d <= .5F; d += .1F)
            straight &= std::abs(path.at(a + d).bend) < .02F && a + d > 0 && a + d < end;
        if (straight) bays.push_back(a);
    }
    struct Arch {
        float half, foot, spring;
    };
    static constexpr std::array<Arch, 2> rows{Arch{.29F, 1.32F, .62F},
                                              Arch{.2F, 2.3F, 1.78F}}; // depths below the walk
    const auto opening = [bays](V t_) {
        const auto next = std::lower_bound(bays.begin(), bays.end(), t_.x - bay / 2);
        if (next == bays.end()) return false;
        const float x = std::abs(t_.x - *next);
        for (const auto &a : rows)
            if (x < a.half && t_.y < a.foot &&
                (t_.y > a.spring || std::hypot(x, a.spring - t_.y) < a.half))
                return true;
        return false;
    };
    const int wall = s.add([courses](const Hit &h, Look &l) { courses(h, l, rgb(0xe2b18f)); });
    s.material(wall).hole = [opening](V, V t_) { return opening(t_); };
    const int inside_ = s.add([bays](const Hit &h, Look &l) { // the rooms behind
        const auto next = std::lower_bound(bays.begin(), bays.end(), h.t.x - bay / 2);
        const int number = static_cast<int>(next - bays.begin());
        const float warm = hash(number, h.t.y > 1.5F ? 2 : 1, 5);
        l.color = rgb(0x6d4f77);
        const float glow = warm < .55F ? 1.F : .12F;
        l.glow = mix(rgb(0xffb35a), rgb(0xff8a5a), hash(number, 9)) *
                 (glow * (.35F + .9F * smooth(.0F, 1.F, fract(h.t.y))));
    });
    const int trim = s.add(plain(rgb(0xd8ba94), .1F, 12)),
              dark = s.add(plain(rgb(0xa77a78), .1F, 8));
    const int gold = s.add(metal(rgb(0xe0aa48), .3F, .2F)),
              teal = s.add(tiles(rgb(0x2f8791), .07F, .06F));
    const auto curtain = [&](int material, float side, float from, float to) {
        m.use(material);
        std::uint32_t before[2]{};
        const int many = static_cast<int>(end / .06F);
        for (int i = 0; i <= many; ++i) {
            const float a = end * static_cast<float>(i) / static_cast<float>(many);
            const auto at = path.at(a);
            const V n = lift(at.left() * (side > 0 ? 1.F : -1.F), 0);
            const auto x = m.vertex(at.beside(side, -from), n, {a, from, 0}),
                       y = m.vertex(at.beside(side, -to), n, {a, to, 0});
            if (i)
                side > 0 ? m.quad(x, before[0], before[1], y) : m.quad(before[0], x, y, before[1]);
            before[0] = x, before[1] = y;
        }
    };
    constexpr float face = walk / 2 + .12F;
    for (const float side : {-1.F, 1.F}) {
        curtain(wall, side * face, .1F, 2.9F), curtain(inside_, side * (face - .16F), .1F, 2.9F);
        // Cornices and the balustrade.
        const auto line = [&](float out, float up) { return beside(road, 0, end, side * out, up); };
        sweep(m.use(trim), line(face, 0),
              {{.06F, -.1F}, {.06F, .012F}, {-.13F, .012F}, {-.13F, -.1F}}, false);
        sweep(m.use(trim), line(face, -1.52F), {{.03F, 0}, {.03F, .05F}, {-.03F, .05F}, {-.03F, 0}},
              false);
        sweep(m.use(trim), line(walk / 2 + .07F, .1F),
              {{.035F, 0}, {.035F, .03F}, {-.035F, .03F}, {-.035F, 0}, {.035F, 0}}, false);
        every(line(walk / 2 + .07F, .01F), end / std::round(end / .105F),
              [&](const Frame &f, int i) {
                  if (i % 9 == 0) {
                      m.use(trim).block(f.moved({0, 0, -.01F}), {.075F, .08F, .16F}, .01F);
                      m.use(gold).ball(f.moved({0, 0, .175F}), .03F, 10);
                  } else {
                      m.use(trim).lathe(f, {{.016F, 0}, {.022F, .03F}, {.01F, .06F}, {.016F, .09F}},
                                        7);
                  }
              });
        for (std::size_t i = 0; i < bays.size(); ++i) {
            const auto at = path.at(bays[i]);
            const Frame f = Frame{at.beside(side * face)}.turned(at.yaw());
            const float out = side;
            for (const auto &a : rows) { // the thickness of the arch, and a moulding round it
                std::vector<P2> shape{{-a.half, -a.foot}};
                for (int k = 0; k <= 12; ++k) {
                    const float q = pi - pi * static_cast<float>(k) / 12;
                    shape.push_back({std::cos(q) * a.half, -a.spring + std::sin(q) * a.half});
                }
                shape.push_back({a.half, -a.foot});
                std::vector<V> ring;
                for (std::size_t k = 0; k < shape.size(); ++k) {
                    ring.push_back(f.at({shape[k].x, out * .01F, shape[k].y}));
                    if (!k) continue;
                    const V p = f.at({shape[k - 1].x, 0, shape[k - 1].y}),
                            q = f.at({shape[k].x, 0, shape[k].y}), in = f.dir({0, -out * .16F, 0});
                    m.use(dark);
                    out > 0 ? m.flat({p, q, q + in, p + in}) : m.flat({q, p, p + in, q + in});
                }
                m.use(trim).tube(ring, .017F, 5);
                m.use(trim).box(f, {-a.half - .05F, -.05F, -a.foot - .03F},
                                {a.half + .05F, .05F, -a.foot});
            }
            if (hash(static_cast<int>(i), side > 0 ? 1 : 0, 31) < .3F) { // banners
                const int cloth = s.add(
                    [one = r.chance(.5F) ? rgb(0x2c7f8a) : rgb(0xc0453f)](const Hit &h, Look &l) {
                        l.color = std::abs(h.t.x) < .02F || std::abs(std::abs(h.t.x) - .07F) < .008F
                                      ? rgb(0xe7c06a)
                                      : one;
                    });
                const V x = f.dir({1, 0, 0});
                const V p = f.at({bay / 2, out * .03F, -.08F});
                const std::array<V, 5> c{p - x * .09F, p - x * .09F - V{0, 0, .52F},
                                         p - V{0, 0, .62F}, p + x * .09F - V{0, 0, .52F},
                                         p + x * .09F};
                const std::array<V, 5> tx{V{-.09F, 0, 0}, V{-.09F, .5F, 0}, V{0, .6F, 0},
                                          V{.09F, .5F, 0}, V{.09F, 0, 0}};
                m.use(cloth), m.flat(c, tx);
            }
        }
    }

    // Round towers at the corners, as high as the view allows.
    Land air(t, [](P2) { return -3.F; }, 0, .01F);
    air.open_view(false);
    const auto sight = [&](P2 p) { return air.room(p) + air.at(p); };
    const int shaft = s.add([courses](const Hit &h, Look &l) { courses(h, l, rgb(0xe9c3a3)); });
    const int pane = s.add(glowing(rgb(0xffb35a), 1.3F, rgb(0x4a2f3a)));
    const int needle = s.add(leaves(rgb(0x2f6b52), rgb(0x4f8f5f), .1F)),
              pot = s.add(plain(rgb(0xc26a4a), .1F));
    for (float a = .4F; a < end - .4F; a += .05F) {
        const auto at = path.at(a);
        const float bend = at.bend;
        // The middle of each bend.
        if (std::abs(bend) < .5F ||
            (std::abs(path.at(a - .6F).bend) > .5F) != (std::abs(path.at(a + .7F).bend) > .5F))
            continue;
        const float side = bend > 0 ? -1.F : 1.F;
        const V foot = at.beside(side * (face + .24F));
        const float room = sight(flat(foot)) - at.p.z;
        const float high = std::min(.75F, room - .52F);
        if (high > .12F) {
            m.use(shaft).lathe(place(foot - V{0, 0, 2.9F}), {{.3F, 0}, {.3F, 2.85F + high}}, 30);
            m.use(trim).lathe(place(foot + V{0, 0, high - .1F}),
                              {{.3F, 0}, {.35F, .05F}, {.35F, .09F}, {.3F, .09F}}, 30);
            m.use(teal).lathe(
                place(foot + V{0, 0, high}),
                {{.34F, 0}, {.36F, .08F}, {.33F, .2F}, {.22F, .32F}, {.08F, .4F}, {0, .46F}}, 30);
            m.use(gold).rod(foot + V{0, 0, high + .44F}, foot + V{0, 0, high + .6F}, .012F),
                m.ball(place(foot + V{0, 0, high + .52F}), .03F, 10);
            for (int k = 0; k < 7; ++k) {
                const P2 d = polar(static_cast<float>(k) * 2 * pi / 7 + .2F, .296F);
                for (const float z : {high - .33F, high - .95F})
                    m.use(pane).block(place(foot + lift(d, z), std::atan2(d.y, d.x)),
                                      {.02F, .07F, .15F}, .008F);
            }
        } else {
            m.use(shaft).lathe(place(foot - V{0, 0, 2.9F}),
                               {{.26F, 0}, {.26F, 2.8F}, {.32F, 2.86F}, {.32F, 2.9F}, {0, 2.9F}},
                               30);
            const float tree = std::min(.62F, room - .1F);
            if (tree > .22F)
                m.use(pot).lathe(place(foot), {{.07F, 0}, {.1F, .1F}, {0, .1F}}, 16), m.use(needle),
                    foliage(m, foot + V{0, 0, .08F + tree / 2}, {.085F, .085F, tree / 2}, 420,
                            .045F, r);
            else
                m.use(gold).ball(place(foot + V{0, 0, .03F}), .07F, 14);
        }
        a += 1.F;
    }

    // In the court: a triangle that cannot be. Only faces towards the viewer
    // exist, so its open end does not show.
    {
        const float k = 3.1F, d = .22F;
        const V dir = Camera::direction() * k, start = lift(uv(-4.F, -1.75F), 2.2F);
        const std::array<V, 4> p{start, start + V{dir.x, 0, 0}, start + V{dir.x, 0, dir.z},
                                 start + dir};
        const auto bar = [&](V low, V high, bool cap) {
            m.use(gold);
            if (cap)
                m.flat({{high.x, low.y, low.z},
                        {high.x, high.y, low.z},
                        {high.x, high.y, high.z},
                        {high.x, low.y, high.z}});
            m.flat({{low.x, low.y, low.z},
                    {high.x, low.y, low.z},
                    {high.x, low.y, high.z},
                    {low.x, low.y, high.z}});
            m.flat({{low.x, low.y, high.z},
                    {high.x, low.y, high.z},
                    {high.x, high.y, high.z},
                    {low.x, high.y, high.z}});
        };
        const V half{d / 2, d / 2, d / 2};
        bar(p[1] - half, p[0] + V{-d / 2, d / 2, d / 2}, false);
        bar(p[2] - half, p[1] + half - V{0, 0, d}, true);
        bar(p[2] + V{-d / 2, d / 2, -d / 2}, p[3] + half, true);
        const V foot = p[2] - V{0, 0, d / 2};
        m.use(shaft).lathe(
            place(foot - V{0, 0, 2.6F}),
            {{.22F, 0}, {.16F, .3F}, {.14F, 2.4F}, {.24F, 2.52F}, {.24F, 2.6F}, {0, 2.6F}}, 24);
    }
    // Doves.
    const int dove = s.add(plain(rgb(0xdcd6cc)));
    for (int i = 0; i < 22; ++i) {
        const V c = lift(uv(r(-3.F, 15.F), r(-12.F, 1.F)), r(1.4F, 3.6F));
        const Frame f = place(c, r(0, 6.F), r(.8F, 1.2F));
        const float up = r(-.02F, .07F);
        m.use(dove).blob(f.sized({1.9F, .7F, .6F}), .035F, 6, [](V) { return 0.F; });
        for (const float side : {-1.F, 1.F})
            m.flat({f.at({.03F, 0, .01F}), f.at({-.04F, 0, .01F}), f.at({-.05F, side * .13F, up}),
                    f.at({.0F, side * .11F, up})}),
                m.flat({f.at({.0F, side * .11F, up}), f.at({-.05F, side * .13F, up}),
                        f.at({-.04F, 0, .01F}), f.at({.03F, 0, .01F})});
    }

    start_gantry(
        w,
        {.post = trim, .board = dark, .checks = checker(w), .lamp = s.add(plain(rgb(0x2c2430)))});
    start_marks(w, trim, checker(w));
    paint_records(w);
}

const Register add{{28, "penrose", "Penrose", "An impossible palace",
                    "The roof walk climbs all the way round, and after one lap you are back where "
                    "you began. Do not think about it. Drive.",
                    3, "endless climb, square corners, two laps", layout, dress}};

} // namespace
} // namespace studio

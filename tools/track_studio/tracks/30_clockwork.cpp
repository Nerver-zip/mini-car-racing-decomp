#include "../catalogue.hpp"
#include "../props.hpp"

#include <numeric>

namespace studio {
namespace {

// Inside a great clock. The road runs on the rims of eight wheels that drive
// each other: right round every large one, left round every small one. Where
// two wheels meet, the next one lies lower, or the road has to climb.
struct Wheel {
    P2 c; // in u and v, like everything here
    float r; // of the middle of the road
    float from, to; // the part with road, as angles; it falls on large wheels
    float z0, z1;
    [[nodiscard]] bool large() const { return to < from; }
};
constexpr float wide = 1.02F;

std::vector<Wheel> wheels() {
    struct Part {
        P2 c;
        float r, small, z0, z1, y0, y1;
    };
    const std::array<Part, 4> large{
        {{{-6.5F, .2F}, 4.F, 1.3F, 1.1F, 1.1F, .84F, .84F}, // the dial
         {{2.F, 3.2F}, 3.2F, 1.5F, .55F, .55F, .55F, .72F}, // the great wheel
         {{9.F, -.8F}, 2.6F, 1.6F, .74F, .74F, .74F, .5F}, // the balance
         {{2.5F, -5.4F}, 2.4F, 2.2F, .42F, .66F, .66F, 1.08F}}}; // the spring
    std::array<P2, 4> middle;
    for (std::size_t i = 0; i < 4;
         ++i) { // a small wheel touches two large ones, on the outside of the loop
        const Part &a = large[i], &b = large[(i + 1) % 4];
        const P2 d = b.c - a.c;
        const float ra = a.r + a.small, rb = b.r + a.small, far = length(d),
                    x = (far * far + ra * ra - rb * rb) / (2 * far),
                    y = std::sqrt(std::max(0.F, ra * ra - x * x));
        const P2 along_ = d * (1 / far), left{-along_.y, along_.x};
        middle[i] = a.c + along_ * x + left * y;
    }
    const auto angle = [](P2 v) { return std::atan2(v.y, v.x); };
    std::vector<Wheel> all;
    for (std::size_t i = 0; i < 4; ++i) {
        const Part &a = large[i], &b = large[(i + 1) % 4];
        float in = angle(middle[(i + 3) % 4] - a.c), out = angle(middle[i] - a.c);
        while (out > in) out -= 2 * pi;
        all.push_back({a.c, a.r, in, out, a.z0, a.z1});
        float first = angle(a.c - middle[i]), last = angle(b.c - middle[i]);
        while (last < first) last += 2 * pi;
        all.push_back({middle[i], a.small, first, last, a.y0, a.y1});
    }
    return all;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 14;
    std::vector<Knot> k;
    std::vector<P2> meets; // where one wheel hands over to the next
    for (const Wheel &g : wheels()) {
        const int n = static_cast<int>(std::abs(g.to - g.from) * g.r / .1F);
        for (int i = 0; i < n; ++i) {
            const float f = (static_cast<float>(i) + .5F) / static_cast<float>(n),
                        a = mix(g.from, g.to, f);
            k.push_back(at_uv(g.c.x + g.r * std::cos(a), g.c.y + g.r * std::sin(a),
                              mix(g.z0, g.z1, smooth(0, 1, f)), wide));
        }
        meets.push_back(g.c + polar(g.to, g.r));
    }
    auto &road = t.road("rims", Path::points(k, true));
    const auto at = [&](P2 q) { return road.path.where(uv(q.x, q.y)); };
    for (const std::size_t i : {0U, 1U}) road.gap.set(at(meets[i]) - .27F, at(meets[i]) + .27F, 1);
    const auto all = wheels();
    const auto on = [&](std::size_t i, float f) {
        return at(all[i].c + polar(mix(all[i].from, all[i].to, f), all[i].r));
    };
    road.open_right.set(on(4, .25F), on(4, .8F), 1);
    t.no_lines = {{on(0, .72F), on(2, .12F), 1, 0}};
    t.start = on(0, .3F), t.laps = 2;
    t.checkpoints = {on(2, .5F), on(4, .4F), on(6, .5F), on(7, .7F)};
    t.fall = [](P2) { return -.5F; };
}

// A flat ring whose outer edge may have teeth: `outer` gives the radius.
void ring(Mesh &m, const Frame &f, float inner, const std::function<float(int)> &outer, int steps,
          float low, float high, float from = 0, float to = 2 * pi,
          const std::function<bool(V)> &keep = {}) {
    for (int i = 0; i < steps; ++i) {
        const float a = mix(from, to, static_cast<float>(i) / static_cast<float>(steps)),
                    b = mix(from, to, static_cast<float>(i + 1) / static_cast<float>(steps));
        const float ra = outer(i), rb = outer((i + 1) % (to - from > 6.28F ? steps : steps + 1));
        const auto at = [&](float angle, float radius, float z) {
            return f.at({radius * std::cos(angle), radius * std::sin(angle), z});
        };
        if (keep && !(keep(at(a, inner + .1F, high)) && keep(at(a, (inner + ra) / 2, high)) &&
                      keep(at(a, ra, high))))
            continue;
        const std::array<V, 4> top{at(a, inner, high), at(a, ra, high), at(b, rb, high),
                                   at(b, inner, high)};
        const std::array<V, 4> place_{V{inner * std::cos(a), inner * std::sin(a), 0},
                                      V{ra * std::cos(a), ra * std::sin(a), 0},
                                      V{rb * std::cos(b), rb * std::sin(b), 0},
                                      V{inner * std::cos(b), inner * std::sin(b), 0}};
        m.flat(top, place_);
        m.flat({at(a, ra, low), at(b, rb, low), at(b, rb, high), at(a, ra, high)});
        if (inner > .01F)
            m.flat({at(b, inner, low), at(a, inner, low), at(a, inner, high), at(b, inner, high)});
    }
}
// Four steps for each tooth.
std::function<float(int)> teeth(float root, float tall) {
    return [=](int i) { return i % 4 == 1 || i % 4 == 2 ? root + tall : root; };
}

struct Metals {
    int brass{}, bronze{}, steel{}, blued{}, gold{}, ruby{}, dark{};
};
// A whole wheel: rim, spokes, hub, jewel.
void gear(Mesh &m, const Frame &f, float radius, float thick, int spokes, int rim,
          const Metals &with, float rim_width = .2F) {
    const int count = std::max(8, static_cast<int>(radius * 2 * pi / .15F));
    const float tall = std::min(.09F, radius * .16F);
    m.use(rim);
    if (spokes == 0)
        ring(m, f, 0, teeth(radius - tall, tall), count * 4, 0, thick);
    else {
        ring(m, f, radius - tall - rim_width * std::min(1.F, radius), teeth(radius - tall, tall),
             count * 4, 0, thick);
        for (int i = 0; i < spokes; ++i) {
            const Frame g = f.turned(2 * pi * static_cast<float>(i) / static_cast<float>(spokes));
            m.prism(g.moved({0, 0, thick * .15F}),
                    {{0, -.1F * radius},
                     {radius * .8F, -.04F * radius},
                     {radius * .8F, .04F * radius},
                     {0, .1F * radius}},
                    thick * .7F, .006F);
        }
    }
    m.lathe(f,
            {{radius * .24F, 0},
             {radius * .24F, thick + .02F},
             {radius * .2F, thick + .035F},
             {radius * .11F, thick + .035F},
             {radius * .09F, thick + .02F}},
            24);
    m.use(with.ruby).ball(f.moved({0, 0, thick + .005F}).sized(1), radius * .09F, 14);
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto all = wheels();
    sun(s, 38, 46, {2.5F, 2.2F, 1.75F}, rgb(0x66708a), rgb(0xa88f74), .03F);
    s.bloom = .22F, s.bloom_from = 1.F, s.saturation = 1.03F;
    const auto at = [&](P2 q) { return path.where(uv(q.x, q.y)); };
    const auto on = [&](std::size_t i, float f) {
        return at(all[i].c + polar(mix(all[i].from, all[i].to, f), all[i].r));
    };
    Land floor_(t, [](P2) { return -3.F; }, 0, .01F); // only to ask for distance and sight
    floor_.open_view(false);

    // ---- metals
    const auto polished = [&](V color, float mirror, float lines) {
        return s.add([=](const Hit &h,
                         Look &l) { // turned on a lathe, so the light makes two bright wings
            const float radius = std::hypot(h.t.x, h.t.y), turn = std::atan2(h.t.y, h.t.x);
            const float wings = h.n.z > .7F ? std::pow(std::abs(std::cos(turn - .4F)), 6.F) : .3F,
                        fine = noise(radius * lines, 1, 11), wear = fbm(h.p * 3.F, 4, 12);
            l.color = color * (.62F + .5F * wings + .16F * (fine - .5F) + .3F * (wear - .5F));
            l.shine = .7F, l.shine_size = 30, l.mirror = mirror, l.rough = .2F;
        });
    };
    const Metals metals{polished(rgb(0xa88a56), .08F, 70),
                        polished(rgb(0x7a5230), .06F, 60),
                        polished(rgb(0x8c949c), .12F, 80),
                        polished(rgb(0x2b4a86), .12F, 60),
                        s.add(metal(rgb(0xb99a5a), .18F, .2F)),
                        s.add([](const Hit &h, Look &l) {
                            l.color = rgb(0xb0163a),
                            l.glow = rgb(0xd01a48) *
                                     (.18F + .5F * std::pow(clamp01(dot(h.view, l.n)), 3.F)),
                            l.shine = 1, l.shine_size = 120, l.mirror = .12F;
                        }),
                        s.add(plain(rgb(0x231d1a), .2F))};

    // ---- the plate at the bottom, with its pattern of overlapping polished spots
    m.use(s.add([](const Hit &h, Look &l) {
         const P2 q = to_uv(flat(h.p));
         const float step = .42F;
         float shade = 0, best = -1;
         const int ix = static_cast<int>(std::floor(h.p.x / step)),
                   iy = static_cast<int>(std::floor(h.p.y / step));
         for (int y = iy - 1; y <= iy + 1; ++y)
             for (int x = ix - 1; x <= ix + 1; ++x) {
                 const P2 c{(static_cast<float>(x) + .5F) * step,
                            (static_cast<float>(y) + .5F) * step},
                     d = flat(h.p) - c;
                 const float far = length(d),
                             order = static_cast<float>(x) * .5F + static_cast<float>(y) + 1000;
                 if (far < step * .72F && order > best) {
                     best = order;
                     const float turn = std::atan2(d.y, d.x);
                     shade = .55F + .75F * std::pow(std::abs(std::cos(turn - .5F)), 5.F) +
                             .12F * noise(far * 90, 1, 21) - .35F * smooth(.66F, .72F, far / step);
                 }
             }
         const float wear = fbm(h.p.x * .5F, h.p.y * .5F, 5, 22);
         l.color = rgb(0x6d5230) * (shade * (.6F + .55F * wear));
         l.color = mix(l.color, rgb(0x2a211a),
                       .5F * smooth(.55F, .75F, fbm(h.p.x * 1.3F, h.p.y * 1.3F, 4, 23)));
         l.shine = .35F, l.shine_size = 25, l.mirror = .04F, l.rough = .3F;
         (void)q;
     })).flat({{-30, -30, 0}, {30, -30, 0}, {30, 30, 0}, {-30, 30, 0}});

    // ---- the rims: a slab under the road, teeth outside, and an own colour for every wheel
    const std::array<V, 8> enamel{rgb(0x24395e), rgb(0x565c63), rgb(0x5d3f2a), rgb(0x565c63),
                                  rgb(0x6a2430), rgb(0x565c63), rgb(0x2f5346), rgb(0x50565e)};
    std::array<float, 8> ends;
    for (std::size_t i = 0; i < 8; ++i) ends[i] = at(all[i].c + polar(all[i].to, all[i].r));
    const auto wheel_at = [ends, all_ = path.length()](float a) {
        std::size_t best = 0;
        float nearest = 1e9F;
        for (std::size_t i = 0; i < 8; ++i) {
            const float d = ends[i] - a, ahead = d < 0 ? d + all_ : d;
            if (ahead < nearest) nearest = ahead, best = i;
        }
        return best;
    };
    const int top = s.add([enamel, wheel_at](const Hit &h, Look &l) {
        const std::size_t i = wheel_at(h.t.x);
        const float side = h.t.y, edge = h.t.z / 2 - std::abs(side),
                    fine = noise(side * 95, h.t.x * .5F, 31),
                    wear = fbm(h.t.x * 2.2F, side * 3, 4, 32),
                    rub = fbm(h.t.x * .8F, side * 9, 4, 33);
        const bool pinion = i % 2 == 1;
        l.color = enamel[i] * (.8F + (pinion ? .3F : .12F) * (fine - .5F) + .5F * (wear - .5F));
        // Tracks of all the wheels that ran here.
        l.color = l.color *
                  (1 - .22F * smooth(.09F, .03F, std::abs(std::abs(side) - .16F)) * (.5F + rub));
        const V gold = rgb(0xc9a050) * (.75F + .4F * fine);
        float mark = smooth(.016F, .008F, std::abs(edge - .06F));
        const float minute = to_line(h.t.x, .28F), five = to_line(h.t.x, 1.4F);
        if (edge > .06F && edge < (five < .02F ? .2F : .12F) && (minute < .008F || five < .02F))
            mark = 1;
        if (std::abs(side) < .011F && fract(h.t.x / .56F) < .5F) mark = std::max(mark, .8F);
        l.color = mix(l.color, gold, mark * smooth(.8F, .55F, rub));
        l.shine = pinion ? .4F : .75F, l.shine_size = pinion ? 25.F : 90.F,
        l.mirror = pinion ? .03F : .05F, l.rough = pinion ? .3F : .05F;
    });
    pave(m, road, top);
    const int under = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xa67f3e) *
                  (.7F + .3F * noise(h.t.x * 3, h.p.z * 90, 34) + .3F * fbm(h.p * 5.F, 3, 35)),
        l.shine = .5F, l.mirror = .05F, l.rough = .3F;
    });
    pave(m, road, under, {.lift = -.012F, .beyond = .1F, .thick = .13F});
    for (std::size_t i = 0; i < 8; ++i) {
        const Wheel &g = all[i];
        const float side = g.large() ? 1.F : -1.F, arc = std::abs(g.to - g.from) * g.r;
        const int n = static_cast<int>(arc / .19F);
        m.use(i % 2 ? metals.steel : metals.brass);
        for (int k = 0; k < n; ++k) {
            const float a = on(i, (static_cast<float>(k) + .5F) / static_cast<float>(n));
            const auto p = path.at(a);
            if (!road.exists(a) || floor_.gap(flat(p.beside(side * (p.width / 2 + .27F)))) < .16F)
                continue;
            const float in = side * (p.width / 2 + .09F), out = side * (p.width / 2 + .25F);
            m.prism(p.frame(0, -.13F), {{-.055F, in}, {.055F, in}, {.028F, out}, {-.028F, out}},
                    .11F, .006F);
        }
    }

    // ---- inside the wheels
    const auto hub = [&](std::size_t i, float z) {
        const Wheel &g = all[i];
        return place(uv(g.c.x, g.c.y), z, uv_yaw);
    };
    const auto rest_of_rim = [&](std::size_t i, int with) { // the part without road
        const Wheel &g = all[i];
        const float low = std::min(g.from, g.to) + (g.large() ? 0 : 2 * pi),
                    high = std::max(g.from, g.to), from = g.large() ? high : high,
                    to = g.large() ? low + 2 * pi : low;
        const int n = std::max(8, static_cast<int>((to - from) * g.r / .19F));
        ring(m.use(with), hub(i, g.z0 - .15F), g.r - wide / 2 - .1F,
             teeth(g.r + wide / 2 + .09F, .16F), n * 4, 0, .13F, from, to,
             [&](V p) { return floor_.gap(flat(p)) > .11F; });
    };
    const auto spokes = [&](std::size_t i, int n, float broad, int with, float reach) {
        for (int k = 0; k < n; ++k) {
            const Frame f =
                hub(i, all[i].z0 - .14F)
                    .turned(2 * pi * static_cast<float>(k) / static_cast<float>(n) + .3F);
            m.use(with).prism(f,
                              {{0, -broad},
                               {reach * .5F, -broad * .55F},
                               {reach, -broad},
                               {reach, broad},
                               {reach * .5F, broad * .55F},
                               {0, broad}},
                              .11F, .014F);
        }
    };
    const auto bearing = [&](std::size_t i, float size, int with) {
        const Frame f = hub(i, 0);
        const float z = all[i].z0;
        m.use(metals.steel).cylinder(f, size * .4F, z, 24);
        m.use(with).lathe(f,
                          {{size, z - .15F},
                           {size, z + .0F},
                           {size * .86F, z + .04F},
                           {size * .6F, z + .04F},
                           {size * .55F, z + .01F},
                           {size * .3F, z + .01F}},
                          40);
        m.use(metals.ruby).ball(f.moved({0, 0, z - size * .06F}), size * .32F, 24);
        for (int k = 0; k < 3; ++k) { // screws of blue steel
            const Frame q =
                f.turned(2.1F * static_cast<float>(k)).moved({size * .73F, 0, z + .04F});
            m.use(metals.blued).cylinder(q, size * .1F, .02F, 16),
                m.use(metals.dark)
                    .box(q, {-size * .09F, -size * .015F, .012F},
                         {size * .09F, size * .015F, .022F});
        }
    };
    // The dial: white enamel, Roman numbers, two hands that stand at ten past ten.
    {
        const Wheel &g = all[0];
        const Frame f = hub(0, g.z0 - .03F);
        const float in = g.r - wide / 2 - .1F;
        rest_of_rim(0, metals.brass);
        m.use(s.add([in](const Hit &h, Look &l) {
             const float radius = std::hypot(h.t.x, h.t.y), turn = std::atan2(h.t.y, h.t.x),
                         age = fbm(h.p.x * 1.1F, h.p.y * 1.1F, 5, 41);
             l.color = rgb(0xb7ad95) * (.86F + .22F * age);
             const float crack =
                 smooth(.012F, .002F, std::abs(fbm(h.p.x * 1.7F, h.p.y * 1.7F, 5, 42) - .5F)) *
                 smooth(.5F, .62F, age);
             l.color = mix(l.color, rgb(0x6b5f4d), .5F * crack);
             // The minutes, and a pattern of waves in the middle.
             const float minute = to_line(turn, pi / 30) * radius,
                         hour = to_line(turn, pi / 6) * radius;
             const V black = rgb(0x23222a);
             if (radius > in - .3F && radius < in - .1F &&
                 (minute < .012F || std::abs(radius - in + .3F) < .008F ||
                  std::abs(radius - in + .1F) < .008F))
                 l.color = black;
             if (radius > in - .3F && radius < in - .1F && hour < .035F) l.color = black;
             if (radius < 1.25F)
                 l.color = mix(rgb(0xa48a55), rgb(0x7d6538),
                               .5F + .5F * std::sin(radius * 60 + 1.5F * std::sin(turn * 24))) *
                           (.8F + .3F * std::pow(std::abs(std::cos(turn - .4F)), 4.F)),
                 l.mirror = .06F;
             if (std::abs(radius - 1.27F) < .02F) l.color = black;
             l.shine = .6F, l.shine_size = 90, l.mirror = .04F;
         })).lathe(f, {{in, -.1F}, {in, .0F}, {0, .0F}}, 96, false);
        const int black = s.add(gloss(rgb(0x1f2028), .05F));
        const std::array<const char *, 12> numbers{"XII", "I",   "II",   "III", "IIII", "V",
                                                   "VI",  "VII", "VIII", "IX",  "X",    "XI"};
        for (std::size_t i = 0; i < 12; ++i) {
            const std::string text = numbers[i];
            const auto broad = [](char c) { return c == 'I' ? .15F : .3F; };
            const float whole = std::accumulate(text.begin(), text.end(), 0.F,
                                                [&](float sum, char c) { return sum + broad(c); });
            // Upright towards the middle of the dial, like on every church.
            const Frame q =
                f.turned(pi / 2 - static_cast<float>(i) * pi / 6 - pi / 2).moved({0, 0, .0F});
            float x = -whole / 2;
            constexpr float low = 1.95F, high = 2.72F;
            const auto bar = [&](float x0, float x1, float thick_) {
                m.use(black).prism(q,
                                   {{x0 - thick_, low},
                                    {x0 + thick_, low},
                                    {x1 + thick_, high},
                                    {x1 - thick_, high}},
                                   .014F, .004F);
            };
            for (const char c : text) {
                const float half = broad(c) / 2, mid = x + half;
                if (c == 'I')
                    bar(mid, mid, .032F);
                else if (c == 'V')
                    bar(mid, mid - half * .7F, .034F), bar(mid, mid + half * .7F, .013F);
                else
                    bar(mid + half * .7F, mid - half * .7F, .034F),
                        bar(mid - half * .7F, mid + half * .7F, .013F);
                x += 2 * half;
            }
            for (const float y : {low, high})
                m.use(black).box(q, {-whole / 2 + .02F, y - .014F, 0},
                                 {whole / 2 - .02F, y + .014F, .014F});
        }
        const auto hand = [&](float angle, float long_, float broad, float z) {
            const Frame q = f.turned(angle).moved({0, 0, z});
            m.use(metals.blued)
                .prism(q,
                       {{-.45F, -broad * .5F},
                        {long_ * .55F, -broad * .32F},
                        {long_ * .55F, broad * .32F},
                        {-.45F, broad * .5F}},
                       .03F, .008F);
            m.torus(q.moved({long_ * .62F, 0, .015F}), long_ * .075F, broad * .28F, 28, 8);
            m.prism(q,
                    {{long_ * .69F, -broad * .3F},
                     {long_ * .76F, -broad * 1.1F},
                     {long_, 0},
                     {long_ * .76F, broad * 1.1F},
                     {long_ * .69F, broad * .3F}},
                    .03F, .008F);
        };
        hand(pi / 2 + pi / 3 - .09F, 1.85F, .16F, .07F), hand(pi / 2 - pi / 3, 2.95F, .11F, .12F);
        m.use(metals.gold).lathe(f, {{.2F, .0F}, {.2F, .17F}, {.13F, .22F}, {0, .24F}}, 28);
        m.use(metals.ruby).ball(f.moved({0, 0, .2F}), .075F, 16);
    }
    // The great wheel: six spokes, and one sees down into the works.
    rest_of_rim(2, metals.brass), spokes(2, 6, .17F, metals.brass, 2.62F),
        bearing(2, .62F, metals.gold);
    // The balance: three spokes, weights on the rim, a blue spring as thin as a hair.
    rest_of_rim(4, metals.gold), spokes(4, 3, .13F, metals.gold, 2.02F),
        bearing(4, .42F, metals.gold);
    {
        std::vector<V> hair;
        const Frame f = hub(4, all[4].z0 + .02F);
        for (int i = 0; i <= 720; ++i) {
            const float a = static_cast<float>(i) * pi / 60,
                        radius = .46F + .112F * a / (2 * pi) * 2.F;
            if (radius < 1.72F)
                hair.push_back(f.at({radius * std::cos(a), radius * std::sin(a), 0}));
        }
        m.use(metals.blued).tube(hair, .017F, 6);
        m.use(metals.steel).block(place(hair.back() - V{0, 0, .05F}, .6F), {.14F, .1F, .1F}, .01F);
    }
    // The spring: a drum with an open lid.
    {
        const Frame f = hub(6, 0);
        m.use(metals.brass)
            .lathe(f, {{1.76F, 0}, {1.76F, .52F}, {1.66F, .52F}, {1.66F, .08F}, {0, .08F}}, 72);
        std::vector<V> coil;
        const int band = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0x6f7f94), rgb(0x3a5688),
                          smooth(.3F, .8F, noise(h.p.x * 2, h.p.y * 2, 51))) *
                      (.75F + .5F * smooth(-.6F, .8F, h.n.x - h.n.y)),
            l.shine = .8F, l.mirror = .1F, l.rough = .2F;
        });
        Line3 spiral;
        for (int i = 0; i <= 900; ++i) {
            const float a = static_cast<float>(i) * pi / 60, radius = 1.6F - a * .0245F;
            if (radius < .34F) break;
            spiral.points.push_back(f.at({radius * std::cos(a), radius * std::sin(a), .1F}));
        }
        sweep(m.use(band), spiral, {{-.022F, 0}, {-.022F, .36F}, {.022F, .36F}, {.022F, 0}}, false);
        m.use(metals.steel).lathe(f, {{.32F, .08F}, {.32F, .5F}, {.26F, .54F}, {.12F, .54F}}, 32),
            m.box(f, {-.09F, -.09F, .5F}, {.09F, .09F, .7F});
        m.use(metals.ruby).ball(f.moved({.21F, 0, .54F}), .035F, 10);
    }
    // Small wheels: two plain ones, one with an anchor that ticks, one flower.
    rest_of_rim(1, metals.steel), rest_of_rim(3, metals.steel);
    for (const std::size_t i : {std::size_t{1}, std::size_t{3}, std::size_t{5}}) {
        const Wheel &g = all[i];
        const float in = g.r - wide / 2 - .08F, z = std::min(g.z0, g.z1) - .13F;
        m.use(i == 5 ? metals.bronze : metals.steel)
            .lathe(hub(i, 0), {{in, z - .12F}, {in, z}, {in - .06F, z + .02F}, {0, z + .02F}}, 48);
        bearing(i, std::min(.4F, in * .6F), metals.gold);
    }
    {
        const float z = .3F;
        const Frame f = hub(7, z);
        m.use(metals.steel); // pointed teeth that lean one way
        ring(
            m, f, 1.02F, [](int i) { return i % 5 == 0   ? 1.5F
                                            : i % 5 == 1 ? 1.44F
                                                         : 1.17F; }, 90,
            0, .07F);
        for (int k = 0; k < 4; ++k)
            m.prism(f.turned(pi / 2 * static_cast<float>(k)),
                    {{0, -.09F}, {1.05F, -.05F}, {1.05F, .05F}, {0, .09F}}, .06F, .008F);
        m.use(metals.gold).lathe(f, {{.22F, 0}, {.22F, .12F}, {.16F, .15F}, {.08F, .15F}}, 24),
            m.use(metals.ruby).ball(f.moved({0, 0, .12F}), .075F, 14);
        const Frame q = f.turned(2.3F).moved({1.05F, 0, .1F});
        m.use(metals.blued)
            .prism(q,
                   {{.42F, -.9F},
                    {.56F, -.95F},
                    {.5F, -.2F},
                    {.62F, 0},
                    {.5F, .2F},
                    {.56F, .95F},
                    {.42F, .9F},
                    {.3F, .2F},
                    {.26F, 0},
                    {.3F, -.2F}},
                   .06F, .01F);
        for (const float y : {-.9F, .9F})
            m.use(metals.ruby).box(q, {.24F, y - .05F, -.05F}, {.5F, y + .05F, .05F});
        m.use(metals.gold).cylinder(q.moved({.44F, 0, .06F}), .1F, .05F, 20);
    }
    // Pillars carry the rims.
    for (std::size_t i = 0; i < 8; ++i)
        for (int k = 0; k < (all[i].large() ? 7 : 3); ++k) {
            const auto p =
                path.at(on(i, (static_cast<float>(k) + .5F) / (all[i].large() ? 7.F : 3.F)));
            m.use(metals.steel)
                .lathe(place(flat(p.p)),
                       {{.16F, 0},
                        {.16F, .04F},
                        {.07F, .08F},
                        {.06F, p.p.z - .24F},
                        {.12F, p.p.z - .16F},
                        {.12F, p.p.z - .1F}},
                       16);
        }

    // ---- barriers: pins of gold with a rail, red enamel where there is none
    for (const auto &wall : t.walls) {
        const Line3 line = beside(wall, .05F);
        for (const float z : {.055F, .11F}) {
            auto rail = line;
            for (V &p : rail.points) p.z += z;
            m.use(z < .1F ? metals.steel : metals.gold)
                .tube(rail.points, z < .1F ? .008F : .014F, 7, line.closed);
        }
        every(line, .27F, [&](const Frame &f, int) {
            m.use(metals.gold).cylinder(f.moved({0, 0, -.03F}), .013F, .14F, 8),
                m.ball(f.moved({0, 0, .125F}), .021F, 9);
        });
    }
    const int warn = s.add([](const Hit &h, Look &l) {
        l.color = fract(h.t.x / .2F) < .5F ? rgb(0xb8262a) : rgb(0xb5a98f), l.shine = .5F;
    });
    stripe(m, road, warn, on(4, .25F), on(4, .8F), -wide / 2 + .05F, .1F);
    const int stripes = s.add([](const Hit &h, Look &l) {
        l.color = fract((h.t.x + h.t.y) / .13F) < .5F ? rgb(0xc99a35) : rgb(0x1f1c1e),
        l.shine = .4F;
    });
    for (const std::size_t i : {0U, 1U})
        stripe(m, road, stripes, ends[i] - .46F, ends[i] - .3F, 0, .96F),
            stripe(m, road, stripes, ends[i] + .3F, ends[i] + .4F, 0, .96F);
    chevrons(m, road, ends[0] - 1.5F, 0, s.add(plain(rgb(0xc9a050), .1F)), .17F, 3, .2F);

    // ---- the works below and around: wheels under wheels
    const auto clear = [&](P2 p, float radius,
                           float high) { // may something of this size stand here?
        for (int k = 0; k <= 12; ++k) {
            const P2 q = p + (k ? polar(static_cast<float>(k) * pi / 6, radius) : P2{});
            const float sight = floor_.room(q) + floor_.at(q);
            if (floor_.gap(q) < .14F && path.at(path.where(q)).p.z - .2F < high) return false;
            if (sight < high) return false;
        }
        return true;
    };
    const auto inside = [&](P2 p, float radius) { // of a wheel that is filled already
        const P2 q = to_uv(p);
        for (const std::size_t i : {0U, 1U, 3U, 5U, 6U, 7U})
            if (length(q - all[i].c) < all[i].r - wide / 2 - .05F + radius) return true;
        if (q.x > -1.3F - radius && q.x < 5.F + radius && q.y > -2.6F - radius * 1.F &&
            q.y < -.7F + radius)
            return true; // the bridge with the name
        for (const std::size_t i : {2U, 4U})
            if (length(q - all[i].c) < .75F + radius) return true;
        return false;
    };
    std::vector<std::array<float, 4>> placed;
    for (int i = 0; i < 9000; ++i) {
        const P2 p = uv(r(-13.5F, 14), r(-13, 13));
        const float radius = i < 2500   ? r(.9F, 1.7F)
                             : i < 5000 ? r(.45F, .9F)
                                        : r(.2F, .45F),
                    z = i < 2500 ? r(.04F, .16F) : r(.1F, .42F), thick = r(.05F, .1F);
        bool fits = !inside(p, radius);
        for (const auto &q : placed) {
            const float far = std::hypot(p.x - q[0], p.y - q[1]);
            if (std::abs(z - q[2]) < .13F ? far < radius + q[3]
                                          : far < std::max(radius, q[3]) * .8F)
                fits = false;
        }
        if (!fits || !clear(p, radius, z + thick + .06F)) continue;
        placed.push_back({p.x, p.y, z, radius});
        const std::array<int, 5> kinds{metals.brass, metals.steel, metals.bronze, metals.gold,
                                       metals.blued};
        m.use(metals.steel).cylinder(place(p), radius * .1F + .02F, z + .01F, 12);
        gear(m, place(p, z, r(0, 6)), radius, thick, radius < .4F ? 0 : 4 + r.pick(3),
             kinds[static_cast<std::size_t>(r.pick(i < 5000 ? 4 : 5))], metals);
    }
    // Bridges with stripes hold the wheels in the middle.
    const int striped = s.add([](const Hit &h, Look &l) {
        const float wave = fract((h.t.x * .8F + h.t.y * .6F) / .24F);
        l.color = rgb(0x9b9484) * (.62F + .5F * wave + .08F * noise(h.t.x * 80, h.t.y * 80, 61)),
        l.shine = .5F, l.mirror = .07F, l.rough = .2F;
        if (h.n.z < .8F) l.color = rgb(0xb9b2a0) * .8F;
    });
    const auto bridge = [&](std::vector<P2> outline, float z, const std::string &text, P2 where,
                            float high) {
        for (P2 &p : outline) p = uv(p.x, p.y);
        m.use(striped).prism(place({0, 0, z}), outline, .1F, .02F);
        if (!text.empty())
            letters(m,
                    Frame{lift(uv(where.x, where.y), z + .102F),
                          {std::sqrt(.5F), std::sqrt(.5F), 0},
                          {-std::sqrt(.5F), std::sqrt(.5F), 0},
                          {0, 0, 1}},
                    text, high, metals.dark, .5F);
        for (std::size_t i = 0; i < outline.size(); i += 3) {
            const P2 mid = std::accumulate(outline.begin(), outline.end(), P2{}) *
                           (1.F / static_cast<float>(outline.size())),
                     p = mix(outline[i], mid, .16F);
            m.use(metals.blued).cylinder(place(p, z + .1F), .1F, .025F, 18),
                m.use(metals.dark)
                    .box(place(p, z + .1F, r(0, 3)), {-.09F, -.014F, .018F}, {.09F, .014F, .028F});
        }
    };
    bridge({{-.6F, -2.3F},
            {3.9F, -2.5F},
            {4.9F, -1.9F},
            {4.7F, -.95F},
            {3.6F, -.75F},
            {-.4F, -.8F},
            {-1.2F, -1.5F}},
           .16F, "TICK TOCK", {2.75F, -1.75F}, .33F);
    // Two bells and a hammer behind the dial; springs, chains and screws everywhere else.
    for (const V &b : {V{-9.3F, 8.4F, 1.15F}, {-5.7F, 9.1F, 1.05F}}) {
        const Frame f = place(uv(b.x, b.y));
        m.use(metals.gold)
            .lathe(f,
                   {{b.z * 1.02F, .5F},
                    {b.z, .56F},
                    {b.z * .9F, .9F},
                    {b.z * .62F, 1.2F},
                    {b.z * .2F, 1.36F},
                    {0, 1.38F}},
                   48),
            m.use(metals.steel).cylinder(f, .06F, 1.5F, 12), m.ball(f.moved({0, 0, 1.5F}), .1F, 14);
    }
    {
        const V foot = lift(uv(-7.5F, 7.4F)), head = lift(uv(-7.5F, 8.3F), 1.05F);
        m.use(metals.steel).rod(foot, head, .035F, 10),
            m.use(metals.bronze)
                .cylinder(Frame{head - lift(uv(.3F, 0)), {0, 0, 1}, lift(uv(0, 1)), lift(uv(1, 0))},
                          .13F, .6F, 24);
    }
    scatter(
        r, 5000, {-16, -16}, {16, 16}, .55F,
        [&](P2 p) {
            if (inside(p, .1F) || !clear(p, .1F, .1F)) return false;
            for (const auto &q : placed)
                if (std::hypot(p.x - q[0], p.y - q[1]) < q[3] + .16F) return false;
            const P2 q = to_uv(p);
            return !(q.x > -1.4F && q.x < 5.1F && q.y > -2.8F && q.y < -.5F);
        },
        [&](P2 p) {
            const Frame f = place(p, 0, r(0, 6));
            const float size = r(.08F, .15F);
            if (r.chance(.6F))
                m.use(metals.blued)
                    .lathe(f, {{size, 0}, {size, .05F}, {size * .85F, .07F}, {0, .07F}}, 20),
                    m.use(metals.dark)
                        .box(f, {-size * .9F, -size * .12F, .05F},
                             {size * .9F, size * .12F, .073F});
            else
                m.use(metals.gold)
                    .lathe(f,
                           {{size * 1.2F, 0},
                            {size * 1.2F, .03F},
                            {size * .8F, .045F},
                            {size * .45F, .045F}},
                           20),
                    m.use(metals.ruby).ball(f.moved({0, 0, .02F}), size * .45F, 12);
        });
    // The chain of the weights runs along the front.
    {
        const Path way = Path::smooth({at_uv(-13, -6.6F), at_uv(-8.5F, -7.4F), at_uv(-5.F, -9.6F),
                                       at_uv(1.F, -10.6F), at_uv(6.5F, -9.F), at_uv(10.F, -6.4F),
                                       at_uv(14.5F, -6.F)},
                                      false);
        int i = 0;
        for (float a = 0; a < way.length(); a += .155F, ++i) {
            const auto p = way.at(a);
            const Frame f = p.frame(0, .1F), g = i % 2 ? Frame{f.o, f.x, f.z, -f.y} : f;
            m.use(metals.gold);
            for (const float side : {-1.F, 1.F})
                m.rod(g.at({-.06F, side * .05F, 0}), g.at({.06F, side * .05F, 0}), .018F, 6);
            m.torus(g.moved({.06F, 0, 0}), .05F, .018F, 10, 6, -pi / 2, pi / 2),
                m.torus(g.moved({-.06F, 0, 0}), .05F, .018F, 10, 6, pi / 2, 3 * pi / 2);
        }
    }
    // A watchmaker's light over the works.
    for (const P2 &q : {P2{1.8F, -.6F}, P2{9.F, 2.6F}, P2{-6.F, -5.F}, P2{4.F, 6.F}})
        s.lights.push_back({lift(uv(q.x, q.y), 2.4F), V{1, .8F, .5F} * 1.1F, 6, .3F});

    start_gantry(
        w,
        {.post = metals.steel, .board = metals.blued, .checks = checker(w), .lamp = metals.dark});
    start_marks(w, metals.gold, checker(w));
    paint_records(w);
}

const Register add{{30, "clockwork", "Clockwork", "Inside a great clock",
                    "Two laps on the rims of eight wheels: round the dial, down to the great "
                    "wheel, over the balance and up along the spring.",
                    5, "narrow rims, constant change of direction, drops between wheels, open edge",
                    layout, dress}};

} // namespace
} // namespace studio

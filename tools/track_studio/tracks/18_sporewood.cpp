#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A knot: the road runs twice round the glade before it closes, and goes over
// and under itself in turn at three places. Every way over is a fallen trunk.
constexpr float ring = 5.1F, swing = 2.6F, wide_u = 1.25F;

V knot(float t) {
    const float r = ring + swing * std::cos(3 * t);
    return {r * std::cos(2 * t + pi / 2) * wide_u, r * std::sin(2 * t + pi / 2),
            .5F + .4F * std::sin(3 * t)};
}

// Where the road is at a turn of the knot, told apart by height at crossings.
float along(const Path &path, float degrees) {
    const V p = knot(degrees * pi / 180), q = lift(uv(p.x, p.y), p.z);
    float best = 1e9F, found = 0;
    for (float a = 0; a < path.length(); a += .02F)
        if (const float d = length(path.at(a).p - q); d < best) best = d, found = a;
    return found;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 6, t.extent = 15;
    std::vector<Knot> k;
    for (int i = 0; i < 42; ++i) {
        const V p = knot(static_cast<float>(i) * 2 * pi / 42);
        k.push_back(at_uv(p.x, p.y, p.z, 1.12F));
    }
    auto &road = t.road("knot", Path::smooth(k, true).graded());
    const auto at = [&](float turn) { return along(road.path, turn); };
    for (const float top : {30.F, 150.F, 270.F})
        road.level.set(at(top) - 1.45F, at(top) + 1.45F, 1),
            t.no_lines.push_back({at(top) - 1.4F, at(top) + 1.4F, 0, 0}),
            t.no_lines.push_back({at(top + 180) - 1.4F, at(top + 180) + 1.4F, 0, 0});
    t.start = at(-4);
    t.checkpoints = {at(60), at(119), at(180), at(239), at(300)};
    t.boosters(road, at(38), 0, 2), t.boosters(road, at(158), 0, 2);
    t.fall = [](P2) { return -1.F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    sun(s, 38, 50, {.95F, 1.15F, 1.75F}, rgb(0x343a78), rgb(0x3a3560), .05F); // a full moon
    s.saturation = 1.12F, s.bloom = .45F, s.bloom_from = .85F, s.exposure = 1.1F;
    w.shadow_color = 0x101428;
    const auto glow_at = [&](V p, V color, float strength, float reach) {
        s.lights.push_back({p, color * strength, reach, .07F});
    };
    std::array<float, 3> tops{along(path, 30), along(path, 150), along(path, 270)};
    const auto above = [&](float a) {
        for (const float top : tops)
            if (std::abs(a - top) < 1.75F) return true;
        return false;
    };

    // ---- the glade with its pond, and moss that shines by itself
    const auto pond = [](P2 p) {
        const P2 q = to_uv(p);
        return std::hypot((q.x + .15F) / 1.75F, (q.y - .1F) / 1.35F) +
               .18F * (fbm(p.x * 1.4F, p.y * 1.4F, 3, 2) - .5F);
    };
    Land ground(
        t,
        [=](P2 p) {
            const P2 q = to_uv(p);
            const float n = fbm(p.x * .8F, p.y * .8F, 5, 3) - .5F;
            const float hill = n * .75F + .04F * noise(p.x * 7, p.y * 7, 4) +
                               .55F * smooth(8.2F, 11.F, q.y) - .6F * smooth(-8.F, -10.5F, q.y);
            return mix(-.32F, hill, smooth(.8F, 1.12F, pond(p)));
        },
        .16F, .8F);
    for (const float top : tops) ground.skip("knot", top - 1.6F, top + 1.6F);
    const int soil = s.add([=](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.3F, p.y * 1.3F, 5, 5), fine = fbm(p.x * 21, p.y * 21, 4, 6),
                    leaf = cells(p.x * 16, p.y * 16, 7).edge();
        V c = mix(rgb(0x3a4a3a), rgb(0x54493f), smooth(.4F, .62F, n)) * (.55F + .8F * fine);
        c = mix(c,
                mix(rgb(0x6a4b32), rgb(0x7f6a45),
                    hash(static_cast<int>(p.x * 16), static_cast<int>(p.y * 16), 8)),
                .55F * smooth(.05F, .16F, leaf) *
                    smooth(.5F, .62F, fbm(p.x * 1.9F, p.y * 1.9F, 3, 9)));
        l.color = c;
        // Threads of living light run through the ground.
        const float vein = std::abs(fbm(p.x * 1.7F, p.y * 1.7F, 5, 10) - .5F),
                    part = smooth(.47F, .62F, fbm(p.x * .55F, p.y * .55F, 3, 11));
        l.glow = V{.05F, .75F, .7F} * (.55F * part * smooth(.016F, .0F, vein)) +
                 V{.1F, .5F, .55F} * (.12F * part * smooth(.07F, .0F, vein));
        bump(l, h.p, .03F, .05F, [](V v) { return fbm(v.x * 9, v.y * 9, 3, 12); });
    });
    ground.lay(m, soil, {-19, -19}, {19, 19}, .06F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 14.5F && std::abs(q.y) < 13.F;
    });
    const int water = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x0f3f5a), rgb(0x1f7a80), fbm(h.p.x * 1.6F, h.p.y * 1.6F, 3, 13)),
        l.glow = V{.02F, .2F, .24F} *
                 (.3F + .9F * smooth(.5F, .7F, fbm(h.p.x * 2.6F, h.p.y * 2.6F, 4, 14)));
        l.mirror = .28F, l.shine = 1.2F, l.shine_size = 160;
        bump(l, h.p, .02F, .035F, [](V v) { return fbm(v.x * 5, v.y * 11, 3, 15); });
    });
    {
        const P2 c = uv(-.15F, .1F);
        m.use(water).flat({lift(c + uv(-2.4F, -1.9F), -.1F), lift(c + uv(2.4F, -1.9F), -.1F),
                           lift(c + uv(2.4F, 1.9F), -.1F), lift(c + uv(-2.4F, 1.9F), -.1F)});
    }

    // ---- the road: trodden earth with flat stones; three fallen trunks
    const int trail = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * 1.3F, h.p.y * 1.3F, 4, 21),
                    fine = fbm(h.p.x * 23, h.p.y * 23, 4, 22), side = std::abs(h.t.y) / (h.t.z / 2);
        V c = mix(rgb(0x8f7f6c), rgb(0x75675c), n) * (.68F + .55F * fine);
        const Cells stone = cells(h.t.x * 3.1F, h.t.y * 3.1F, 23);
        const bool set = hash(stone.id, 5, 24) > .32F && side < .93F;
        if (set)
            c = mix(c,
                    mix(rgb(0xa7a6b4), rgb(0x86869a), hash(stone.id, 6, 25)) * (.72F + .4F * fine),
                    smooth(.09F, .16F, stone.edge()));
        c = c * (1 - .32F * smooth(.3F, .0F, std::abs(std::abs(h.t.y) - .2F) / .5F) *
                         (set ? .4F : 1.F));
        const float moss = smooth(.78F, 1.F, side + .35F * (fine - .5F) + .25F * (n - .5F));
        l.color = mix(c, rgb(0x4a6a48) * (.6F + .6F * fine), moss);
        bump(l, h.p, .02F, .03F, [](V v) { return fbm(v.x * 14, v.y * 14, 3, 26); });
    });
    const int heart = s.add([](const Hit &h, Look &l) { // the split face of a trunk
        const float grain = fbm(h.t.x * 1.6F,
                                h.t.y * 26 + 1.2F * fbm(h.t.x * .9F, h.t.y * 2, 3, 27), 4, 28),
                    side = std::abs(h.t.y) / (h.t.z / 2),
                    crack = std::abs(fbm(h.t.x * .7F, h.t.y * 7, 4, 29) - .5F);
        l.color = mix(rgb(0xb08a5a), rgb(0x7d5a3a), grain) *
                  (.85F + .2F * noise(h.t.x * 30, h.t.y * 90, 30)) * (crack < .012F ? .45F : 1.F);
        l.color =
            mix(l.color, rgb(0x53704a),
                .8F * smooth(.7F, 1.F, side + .5F * (fbm(h.p.x * 2, h.p.y * 2, 3, 31) - .5F)));
    });
    const int rind = s.add([](const Hit &h, Look &l) {
        const float ridge = std::abs(fbm(h.t.x * 2.2F, h.t.y * 9 + h.p.z * 6, 5, 32) - .5F);
        l.color = mix(rgb(0x3f2f26), rgb(0x7a6048), smooth(.0F, .14F, ridge)) *
                  (.7F + .5F * fbm(h.p * 11.F, 3, 33)),
        l.color = mix(l.color, rgb(0x4d7048),
                      .75F * smooth(.55F, .68F, fbm(h.p * 2.3F, 4, 34)) * smooth(-.4F, .5F, h.n.z));
        bump(l, h.p, .03F, .06F, [](V v) { return fbm(v * 9.F, 3, 35); });
    });
    std::vector<std::pair<float, int>> cuts;
    for (const float top : tops) cuts.push_back({top - 1.75F, 0}), cuts.push_back({top + 1.75F, 1});
    std::sort(cuts.begin(), cuts.end());
    pave(m, road, trail, {.from = 0, .to = cuts.front().first}),
        pave(m, road, trail, {.from = cuts.back().first});
    for (std::size_t i = 0; i + 1 < cuts.size(); ++i)
        pave(m, road, cuts[i].second ? trail : heart,
             {.from = cuts[i].first, .to = cuts[i + 1].first});
    for (const float top : tops) {
        // The round belly of the trunk, open to the road below.
        const Line3 middle = beside(road, top - 1.8F, top + 1.8F, 0);
        std::vector<P2> belly;
        for (int i = 0; i <= 14; ++i) {
            const float a = pi * static_cast<float>(i) / 14;
            belly.push_back({-.66F * std::cos(a), -.02F - .27F * std::sin(a)});
        }
        sweep(m.use(rind), middle, belly);
        for (const float side : {-1.F, 1.F}) {
            sweep(m, beside(road, top - 1.8F, top + 1.8F, side * .6F),
                  {{-.045F, -.1F},
                   {-.055F, .03F},
                   {-.02F, .075F},
                   {.03F, .07F},
                   {.055F, .02F},
                   {.045F, -.1F}});
            for (int i = 0; i < 4; ++i) { // stumps of branches
                const float a = top + r(-1.5F, 1.5F);
                const V p = road.on(a, side * .68F, -.08F), out = unit(p - road.on(a, 0, -.08F));
                m.use(rind).rod(p, p + out * r(.12F, .24F) + V{0, 0, r(.03F, .14F)}, .05F, 8,
                                .035F);
            }
        }
    }

    // ---- mushrooms
    const auto cap_paint = [&](V color, V under, float light, float spots, float size) {
        return s.add([=](const Hit &h, Look &l) {
            if (h.n.z < -.12F) {
                l.color = under * .5F,
                l.glow = under * (light * (.75F + .35F * std::sin(std::atan2(h.t.y, h.t.x) * 40)));
                return;
            }
            const float fine = fbm(h.p * (9.F / size), 4, 41);
            l.color = color * (.72F + .5F * fine), l.glow = color * (light * .1F);
            if (spots > 0) {
                const Cells spot = cells(h.p.x * 7 / size + h.p.z * 4 / size, h.p.y * 7 / size, 42);
                if (hash(spot.id, 1, 43) > .25F)
                    l.color =
                        mix(l.color, rgb(0xd8d4c4), smooth(spots + .03F, spots - .03F, spot.near));
            }
            l.shine = .5F, l.shine_size = 30;
        });
    };
    struct Kind {
        int cap;
        V light;
    };
    const V amber{1.F, .52F, .16F}, teal{.1F, .9F, .82F}, rose{1.F, .25F, .62F},
        violet{.55F, .32F, 1.F};
    const std::array<Kind, 4> small{{{cap_paint(rgb(0xb8402f), amber, 1.3F, .26F, .35F), amber},
                                     {cap_paint(rgb(0x2f9a94), teal, 1.5F, 0, .35F), teal},
                                     {cap_paint(rgb(0xb04a80), rose, 1.3F, .2F, .35F), rose},
                                     {cap_paint(rgb(0x6a55b0), violet, 1.5F, 0, .35F), violet}}};
    const std::array<Kind, 4> large{{{cap_paint(rgb(0xb8402f), amber, .95F, .28F, 1.2F), amber},
                                     {cap_paint(rgb(0x2f9a94), teal, 1.F, .2F, 1.2F), teal},
                                     {cap_paint(rgb(0xb04a80), rose, .95F, .24F, 1.2F), rose},
                                     {cap_paint(rgb(0x6a55b0), violet, 1.05F, .2F, 1.2F), violet}}};
    const int stalk = s.add([](const Hit &h, Look &l) {
        l.color =
            mix(rgb(0xc9bfb0), rgb(0x9a8f90), fbm(h.p.x * 14, h.p.y * 14 + h.p.z * 2, 4, 44)) *
            (.8F + .3F * noise(h.p.x * 40, h.p.y * 40, 45));
    });
    const int black = s.add(plain(rgb(0x15151c), .2F)),
              wood = s.add(planks(rgb(0x7a5638), .035F, .4F)),
              window = s.add(glowing(V{1.F, .66F, .26F}, 1.9F)),
              brass = s.add(metal(rgb(0xb8893a), .3F, .25F)), twig = s.add(bark(rgb(0x6a4f38)));
    // Total height, a kind, and how much wider than usual the cap is.
    const auto mushroom = [&](const Frame &f, float high, const Kind &kind, float wide,
                              bool pointed) {
        const float cap = high * .42F * wide, foot = high * .085F;
        const P2 lean = polar(r(0, 6.3F), high * r(.0F, .09F));
        std::vector<V> stem;
        std::vector<float> thick;
        for (int i = 0; i <= 8; ++i) {
            const float a = static_cast<float>(i) / 8;
            stem.push_back(f.at({lean.x * a * a, lean.y * a * a, high * .8F * a - .03F})),
                thick.push_back(foot * (1.45F - .75F * a + .25F * a * a));
        }
        m.use(stalk).tube(stem, thick, 12);
        const Frame g = place(f.at({lean.x, lean.y, high * .7F}), r(0, 6));
        m.lathe(place(f.at({lean.x * .45F, lean.y * .45F, high * .52F})),
                {{foot * 1.05F, .06F * high},
                 {foot * 1.9F, 0},
                 {foot * 2.F, .005F * high},
                 {foot * 1.05F, .075F * high}},
                14);
        const float up = high * .3F;
        if (pointed)
            m.use(kind.cap).lathe(g,
                                  {{foot * .8F, up * .35F},
                                   {cap * .55F, up * .12F},
                                   {cap * .8F, -up * .12F},
                                   {cap * .84F, -up * .1F},
                                   {cap * .74F, up * .3F},
                                   {cap * .5F, up * .72F},
                                   {cap * .2F, up * 1.1F},
                                   {cap * .06F, up * 1.45F},
                                   {0, up * 1.5F}},
                                  22);
        else
            m.use(kind.cap).lathe(g,
                                  {{foot * .8F, up * .3F},
                                   {cap * .7F, up * .1F},
                                   {cap * .97F, up * .02F},
                                   {cap, up * .08F},
                                   {cap * .93F, up * .34F},
                                   {cap * .74F, up * .66F},
                                   {cap * .46F, up * .9F},
                                   {cap * .2F, up * .99F},
                                   {0, up}},
                                  26);
        glow_at(g.at({0, 0, -.05F * high}), kind.light, .55F * std::min(1.6F, high),
                std::max(.6F, high * 1.5F));
    };
    const auto kind_at = [&](P2 p) {
        return static_cast<std::size_t>(
            std::clamp(static_cast<int>(noise(p.x * .45F, p.y * .45F, 46) * 5.4F - .7F), 0, 3));
    };
    const auto limb = [&](std::vector<V> line, std::vector<float> thick, int sides) {
        m.tube(line, thick, sides);
    };
    const auto dry = [&](P2 p) { return pond(p) > 1.12F; };

    // The giants stand behind the last road, taller than the picture.
    for (const V &g : {V{-9.2F, 7.2F, 2.6F},
                       {-5.7F, 9.F, 3.3F},
                       {.4F, 10.1F, 3.9F},
                       {5.9F, 9.2F, 3.F},
                       {9.3F, 7.4F, 2.7F},
                       {12.F, 4.6F, 2.3F},
                       {-12.2F, 3.9F, 2.2F}}) {
        const P2 p = uv(g.x, g.y);
        const float high = std::min(g.z, ground.room(p) - .1F);
        if (high > .8F)
            mushroom(ground.frame(p, 0), high, large[static_cast<std::size_t>(r.pick(4))], 1.05F,
                     false);
    }
    // An old oak with an owl's door and lit windows.
    {
        const P2 p = uv(-2.6F, 9.6F);
        const Frame f = ground.frame(p, uv_yaw, 1, .1F);
        m.use(rind).lathe(
            f, {{.95F, 0}, {.66F, .3F}, {.52F, .8F}, {.48F, 1.6F}, {.56F, 2.5F}, {.4F, 3.4F}}, 26);
        for (int i = 0; i < 9; ++i) {
            const float a = static_cast<float>(i) * .7F;
            limb({f.at({.5F * std::cos(a), .5F * std::sin(a), .5F}),
                  f.at({.95F * std::cos(a), .95F * std::sin(a), .14F}),
                  f.at({1.5F * std::cos(a), 1.5F * std::sin(a), -.02F})},
                 {.17F, .12F, .04F}, 9);
        }
        for (const V &b :
             {V{-1.5F, -.2F, 2.7F}, {1.6F, -.1F, 2.9F}, {-.9F, -.5F, 3.2F}, {1.F, -.5F, 3.3F}})
            limb({f.at({b.x * .15F, 0, b.z - .7F}), f.at({b.x * .6F, b.y * .5F, b.z - .25F}),
                  f.at({b.x, b.y, b.z})},
                 {.2F, .13F, .07F}, 10);
        const int leaf = s.add(leaves(rgb(0x2f5a4a), rgb(0x4a6a78), .2F));
        for (const V &c :
             {V{-1.6F, -.2F, 3.F}, {1.7F, -.1F, 3.2F}, {-.6F, -.4F, 3.5F}, {.8F, -.4F, 3.6F}})
            foliage(m, f.at(c), {.85F, .85F, .5F}, leaf, .075F, r);
        for (const V &c : {V{-.16F, -.55F, 1.05F}, {.19F, -.53F, 1.35F}, {-.08F, -.52F, 1.72F}})
            m.use(wood).ball(Frame{f.at(c)}, .115F, 16),
                m.use(window).ball(Frame{f.at(c) - f.y * .035F}, .092F, 16),
                glow_at(f.at(c) - f.y * .3F, amber, .4F, 1.1F);
        m.use(wood).prism(Frame{f.at({0, -.68F, .02F}), f.x, f.z, f.y * -1.F},
                          {{-.15F, 0},
                           {.15F, 0},
                           {.15F, .32F},
                           {.09F, .42F},
                           {0, .46F},
                           {-.09F, .42F},
                           {-.15F, .32F}},
                          .05F),
            m.use(brass).ball(place(f.at({.09F, -.74F, .2F})), .017F, 8);
    }
    // Homes in mushrooms: one hamlet in every loop of the knot, one in front.
    const auto home = [&](P2 p, float high, std::size_t kind) {
        const Frame f = ground.frame(p, uv_yaw + r(-.3F, .3F));
        const float k = high;
        m.use(stalk).lathe(
            f, {{.27F * k, -.05F}, {.25F * k, .1F * k}, {.2F * k, .35F * k}, {.17F * k, .6F * k}},
            18);
        m.use(small[kind].cap)
            .lathe(f,
                   {{.12F * k, .62F * k},
                    {.4F * k, .52F * k},
                    {.47F * k, .53F * k},
                    {.44F * k, .66F * k},
                    {.33F * k, .82F * k},
                    {.17F * k, .93F * k},
                    {0, .97F * k}},
                   26);
        m.use(wood).prism(Frame{f.at({-.05F * k, -.215F * k, 0}), f.x, f.z, f.y * -1.F},
                          {{-.07F * k, 0},
                           {.07F * k, 0},
                           {.07F * k, .17F * k},
                           {0, .23F * k},
                           {-.07F * k, .17F * k}},
                          .05F * k),
            m.use(brass).ball(place(f.at({-.02F * k, -.275F * k, .1F * k})), .011F * k, 6);
        for (const V &c : {V{.11F, -.185F, .33F}, {-.09F, -.17F, .43F}})
            m.use(wood).ball(place(f.at(c * k)), .058F * k, 12),
                m.use(window).ball(place(f.at(c * k) - f.y * (.022F * k)), .046F * k, 12);
        m.use(rind).box(f, {.17F * k, .02F * k, .7F * k}, {.25F * k, .1F * k, 1.02F * k});
        glow_at(f.at({0, -.5F * k, .3F * k}), amber, .5F * k, 1.5F * k);
        for (int i = 1; i < 6; ++i) {
            const P2 q = p + uv(-.05F * k + .03F * std::sin(static_cast<float>(i) * 2.F),
                                -.2F * k - .09F * static_cast<float>(i));
            if (ground.gap(q) > .05F)
                m.use(trail).ball(Frame{lift(q, ground.at(q) - .012F)}.sized(V{1, 1, .5F}), .036F,
                                  9);
        }
    };
    std::vector<P2> homes;
    scatter(
        r, 9000, {-13, -13}, {13, 13}, 1.05F,
        [&](P2 p) {
            return ground.gap(p) > .42F && ground.room(p) > .62F && dry(p) &&
                   (std::hypot(to_uv(p).x / 1.25F, to_uv(p).y) < 8 || to_uv(p).y < -6.8F) &&
                   noise(p.x * .5F, p.y * .5F, 47) > .4F;
        },
        [&](P2 p) {
            if (homes.size() < 15)
                homes.push_back(p),
                    home(p, std::min(ground.room(p) * .95F, r(.65F, .95F)), kind_at(p));
        });
    const auto free = [&](P2 p, float need) {
        if (ground.gap(p) < need || !dry(p)) return false;
        for (const P2 &h : homes)
            if (length(p - h) < .42F) return false;
        return true;
    };

    // Rows of small ones light both edges of the road on the ground.
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .075F), [&](P2 p) {
                 const auto n = path.nearest(p, 3.F);
                 return above(n.s) && n.distance < .8F ? 1 : 0;
             })) {
            if (kind || line.points.size() < 4) continue;
            std::vector<V> rope;
            for (std::size_t i = 0; i < line.points.size(); ++i) {
                const V p = line.points[i];
                rope.push_back(p +
                               V{.025F * std::sin(static_cast<float>(i) * .9F),
                                 .025F * std::cos(static_cast<float>(i) * .7F),
                                 .02F + .035F * std::abs(std::sin(static_cast<float>(i) * .23F))});
            }
            m.use(rind).tube(rope, .036F, 7);
            every(line, .5F, [&](const Frame &f, int i) {
                const P2 p = flat(f.o);
                const float turn = path.nearest(p, 3.F).s;
                for (const float top : tops)
                    if (std::abs(turn - top) < 1.F) return;
                const std::size_t k = kind_at(p);
                for (int j = 0; j < 3; ++j) {
                    const float high = r(.09F, .2F), wide = high * .5F;
                    const Frame g = place(f.o + V{r(-.07F, .07F), r(-.07F, .07F), 0});
                    m.use(stalk).cylinder(g, high * .1F, high * .8F, 7);
                    m.use(small[k].cap)
                        .lathe(g,
                               {{.01F, high * .8F},
                                {wide, high * .68F},
                                {wide * .95F, high * .8F},
                                {wide * .5F, high},
                                {0, high * 1.05F}},
                               11);
                }
                if (i % 2 == 0) glow_at(f.o + V{0, 0, .2F}, small[k].light, .24F, .95F);
            });
        }

    // Groups of all sizes between, with ferns, toadstools in rings, stones, logs.
    scatter(
        r, 16000, {-14, -14}, {14, 14}, .5F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 14 && std::abs(q.y) < 12 && free(p, .2F) &&
                   ground.room(p) > .22F && fbm(p.x * .8F, p.y * .8F, 3, 48) > .42F;
        },
        [&](P2 p) {
            const float room = ground.room(p), high = std::min(room * .9F, r(.25F, 1.25F));
            const std::size_t k = kind_at(p);
            mushroom(ground.frame(p), high, high > .7F ? large[k] : small[k], r(.85F, 1.15F),
                     r.chance(.35F));
            for (int i = 0; i < 4; ++i) {
                const P2 q = p + polar(r(0, 6.3F), r(.12F, .3F));
                if (!free(q, .08F)) continue;
                const float h = std::min(ground.room(q) * .8F, r(.08F, .26F));
                if (h < .05F) continue;
                const Frame g = ground.frame(q);
                m.use(stalk).cylinder(g, h * .09F, h * .8F, 7), m.use(small[k].cap)
                                                                    .lathe(g,
                                                                           {{.01F, h * .75F},
                                                                            {h * .45F, h * .66F},
                                                                            {h * .42F, h * .8F},
                                                                            {h * .2F, h},
                                                                            {0, h * 1.04F}},
                                                                           12);
            }
        });
    const int fern = s.add(leaves(rgb(0x3f7a5a), rgb(0x5f9a6a), .3F)),
              blue = s.add(leaves(rgb(0x3f6a8a), rgb(0x5f7ab0), .4F)),
              stone = s.add(rock(rgb(0x7a7a90), rgb(0x454560), 2.2F));
    scatter(
        r, 30000, {-15, -15}, {15, 15}, .17F,
        [&](P2 p) {
            return free(p, .1F) && ground.room(p) > .12F &&
                   fbm(p.x * 1.6F, p.y * 1.6F, 3, 49) > .5F;
        },
        [&](P2 p) {
            const V foot = lift(p, ground.at(p));
            const float high = std::min(ground.room(p), r(.12F, .32F));
            m.use(noise(p.x * .8F, p.y * .8F, 50) > .55F ? blue : fern);
            for (int i = 0; i < 7; ++i) { // fronds that bow outwards
                const P2 d = polar(static_cast<float>(i) * .9F + r(-.3F, .3F));
                V last = foot;
                for (int k = 1; k <= 4; ++k) {
                    const float a = static_cast<float>(k) / 4;
                    const V q = foot +
                                V{d.x * high * a, d.y * high * a, high * (1.5F * a - .95F * a * a)},
                            n = V{-d.y, d.x, 0} * (high * .16F * (1.15F - a));
                    m.flat({last - n, q - n * .7F, q + n * .7F, last + n});
                    last = q;
                }
            }
        });
    scatter(
        r, 5000, {-15, -15}, {15, 15}, .35F,
        [&](P2 p) { return free(p, .12F) && ground.room(p) > .1F && fbm(p.x, p.y, 3, 51) > .54F; },
        [&](P2 p) {
            const float k = std::min(ground.room(p) * .6F, r(.05F, .16F));
            boulder(m.use(stone), lift(p, ground.at(p)), {k * 1.3F, k, k * .8F}, r, 8);
        });
    // Tall trunks in front, where they hide nothing, and at the far edge.
    for (const V &g : {V{-13.F, 7.F, 3.2F},
                       {13.2F, 7.5F, 3.F},
                       {3.2F, 10.6F, 3.6F},
                       {8.F, 10.4F, 3.4F},
                       {-8.F, 10.8F, 3.4F}}) {
        const P2 p = uv(g.x, g.y);
        const float high = std::min(g.z, ground.room(p));
        if (high < 1) continue;
        m.use(rind).lathe(ground.frame(p, r(0, 6), 1, .1F),
                          {{.4F, 0}, {.24F, .35F}, {.19F, high * .6F}, {.16F, high}}, 16);
    }

    // ---- those who live here
    const int shell = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0xb88a4a), rgb(0x7a4a2a), .5F + .5F * std::sin(h.p.x * 60 + h.p.z * 80)),
        l.shine = .6F;
    }),
              flesh = s.add(plain(rgb(0xa79a80), .1F)),
              firefly = s.add(glowing(V{1.F, .9F, .35F}, 5.F));
    scatter(
        r, 900, {-12, -12}, {12, 12}, 2.2F,
        [&](P2 p) { return free(p, .16F) && ground.room(p) > .3F && ground.gap(p) < .7F; },
        [&](P2 p) {
            const Frame f = ground.frame(p, r(0, 6.3F));
            m.use(flesh), limb({f.at({-.17F, 0, .015F}), f.at({0, 0, .03F}), f.at({.12F, 0, .035F}),
                                f.at({.18F, 0, .1F})},
                               {.012F, .04F, .036F, .03F}, 9);
            for (const float side : {-1.F, 1.F})
                m.rod(f.at({.18F, side * .012F, .11F}), f.at({.22F, side * .035F, .18F}), .006F, 5),
                    m.use(black).ball(place(f.at({.22F, side * .035F, .185F})), .012F, 7),
                    m.use(flesh);
            for (int i = 0; i < 26; ++i) {
                const float a = static_cast<float>(i) * .42F,
                            k = .088F * (1 - static_cast<float>(i) / 30);
                m.use(shell).ball(
                    place(f.at({-.03F + k * std::cos(a), .018F * std::sin(static_cast<float>(i)),
                                .115F + k * std::sin(a)})),
                    .028F + .32F * k, 8);
            }
        });
    { // an owl on the sign to the start, and moths round the lamps
        const Folk people = folk(w);
        scatter(
            r, 900, {-12, -12}, {12, 12}, 1.3F,
            [&](P2 p) { return free(p, .14F) && ground.room(p) > .3F && ground.gap(p) < .4F; },
            [&](P2 p) { person(m, ground.frame(p, r(0, 6.3F)), people, r, r.chance(.5F), .85F); });
    }
    for (int i = 0; i < 150; ++i) {
        const P2 p = uv(r(-13, 13), r(-10, 10));
        const float room = std::min(1.5F, ground.room(p));
        if (ground.gap(p) < .15F || room < .25F) continue;
        const V q = lift(p, ground.at(p) + r(.18F, room));
        m.use(firefly).ball(place(q), .013F, 6);
        if (i % 3 == 0) glow_at(q, V{1.F, .85F, .3F}, .1F, .7F);
    }
    // Lilies on the pond, with lights in the flowers, and a jetty.
    const int pad = s.add(plain(rgb(0x3f7a5a), .15F)), petal = s.add([](const Hit &, Look &l) {
        l.color = rgb(0xd8b0d0), l.glow = V{.7F, .25F, .6F} * .5F;
    });
    scatter(
        r, 1200, uv(0, 0) - P2{2, 2}, uv(0, 0) + P2{2, 2}, .24F,
        [&](P2 p) { return pond(p) < .84F && noise(p.x * 2, p.y * 2, 52) > .42F; },
        [&](P2 p) {
            const float k = r(.07F, .14F), turn = r(0, 6);
            std::vector<P2> leaf{{0, 0}};
            for (int i = 0; i <= 14; ++i)
                leaf.push_back(polar(turn + .25F + static_cast<float>(i) * .413F, k));
            m.use(pad).prism(place(lift(p, -.095F)), leaf, .008F);
            if (r.chance(.4F)) {
                for (int i = 0; i < 9; ++i) {
                    const P2 d = polar(static_cast<float>(i) * .7F, .055F);
                    m.use(petal).flat(
                        {lift(p, -.08F), lift(p + d * .6F + P2{-d.y, d.x} * .3F, -.05F),
                         lift(p + d, -.02F), lift(p + d * .6F - P2{-d.y, d.x} * .3F, -.05F)});
                }
                glow_at(lift(p, .08F), rose, .16F, .7F);
            }
        });

    // ---- mist between the trees, moonbeams from above
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        const float y = (q.y * Camera::down * std::sqrt(2.F) + p.z * Camera::up) / 281.6F;
        c = mix(c, V{.10F, .12F, .27F},
                .1F + .4F * smooth(5.5F, 11.F, q.y) + .3F * smooth(-8.F, -11.F, q.y));
        c = mix(c, V{.12F, .2F, .3F},
                .3F * smooth(.12F, -.25F, p.z) *
                    smooth(.45F, .65F, fbm(q.x * .6F, q.y * .8F, 3, 61)));
        return c +
               V{.05F, .07F, .13F} * (smooth(.5F, .68F, fbm((q.x + .5F * y) * 1.2F, 7.F, 4, 62)) *
                                      smooth(-2.6F, 3.F, y));
    };
    const int moss = s.add(plain(rgb(0x53704a), .3F));
    start_gantry(w, {.post = twig, .board = moss, .checks = checker(w), .lamp = black});
    mark(w, road, black,
         {.paint = rgb(0xd8fff2),
          .board = rgb(0x1a2430),
          .stripes = rgb(0x4ff0d0),
          .edges = true,
          .wear = .1F,
          .glow = .55F});
    start_marks(w, stalk, checker(w));
    paint_records(w);
}

const Register add{
    {18, "sporewood", "Sporewood", "Glowing forest at night",
     "A road tied in a knot under giant mushrooms: three times over a fallen trunk, three times "
     "under it.",
     3, "trefoil knot with three crossings, constant climbs and dips, long flowing bends", layout,
     dress}};

} // namespace
} // namespace studio

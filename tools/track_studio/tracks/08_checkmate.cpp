#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A chess board that has come apart into its sixty-four blocks. They stand
// higher from row to row, and the road is a knight's tour over them: two
// squares on, one to the side, again and again. The empty squares hold a game
// that is one move from its end.
constexpr float cell = 1.95F;
struct Stop {
    float c, r;
};
constexpr std::array<Stop, 28> tour{{{1, 0}, {3, 0}, {3, 1}, {5, 1}, {5, 0}, {7, 0}, {7, 2},
                                     {6, 2}, {6, 4}, {7, 4}, {7, 6}, {5, 6}, {5, 7}, {3, 7},
                                     {3, 5}, {4, 5}, {4, 3}, {2, 3}, {2, 5}, {1, 5}, {1, 7},
                                     {0, 7}, {0, 4}, {1, 4}, {1, 2}, {0, 2}, {0, 0}, {1, 0}}};
constexpr float rise = .19F, table = -.6F, gap_from = 5.69F,
                gap_to = 5.36F; // the gap lies between rows 5 and 6 of the first column

P2 spot(float c, float r) {
    return uv((c - 3.5F) * cell, (r - 3.5F) * cell);
} // centre of square (c, r)
float height_of(float row) { return rise * row; }

// A turned profile smoothed by Chaikin cuts, so that edges roll over and no facets show.
// The first and last points stay on the axis.
std::vector<P2> turned_profile(std::initializer_list<P2> points, int passes = 3) {
    std::vector<P2> cur(points);
    for (int k = 0; k < passes; ++k) {
        std::vector<P2> next;
        next.push_back(cur.front());
        for (std::size_t i = 0; i + 1 < cur.size(); ++i) {
            const P2 a = cur[i], b = cur[i + 1];
            next.push_back(P2{.75F * a.x + .25F * b.x, .75F * a.y + .25F * b.y});
            next.push_back(P2{.25F * a.x + .75F * b.x, .25F * a.y + .75F * b.y});
        }
        next.push_back(cur.back());
        cur.swap(next);
    }
    return cur;
}

enum class Piece { pawn, rook, knight, bishop, queen, king };
// Stands on the board at `f`, whose scale is its height. Materials: the wood, and a dark eye.
void piece(Mesh &m, const Frame &f, Piece kind, int wood, int eye) {
    constexpr int facets = 40;
    m.use(wood);
    switch (kind) {
    case Piece::pawn:
        m.lathe(f,
                turned_profile({{0, 0},
                                {.33F, 0},
                                {.34F, .035F},
                                {.3F, .07F},
                                {.2F, .11F},
                                {.13F, .18F},
                                {.12F, .3F},
                                {.18F, .4F},
                                {.22F, .5F},
                                {.12F, .58F},
                                {.1F, .66F},
                                {.18F, .74F},
                                {.2F, .82F},
                                {.14F, .9F},
                                {.03F, .95F},
                                {0, .97F}}),
                facets);
        break;
    case Piece::rook:
        m.lathe(f,
                turned_profile({{0, 0},
                                {.36F, 0},
                                {.37F, .04F},
                                {.3F, .08F},
                                {.22F, .14F},
                                {.2F, .22F},
                                {.2F, .6F},
                                {.24F, .68F},
                                {.27F, .72F},
                                {.28F, .8F},
                                {.3F, .84F},
                                {.3F, .9F},
                                {.26F, .93F},
                                {0, .94F}}),
                facets);
        for (int k = 0; k < 4; ++k)
            m.block(f.turned(static_cast<float>(k) * pi / 2).moved({.22F, 0, .88F}),
                    {.12F, .14F, .16F}, .02F);
        break;
    case Piece::bishop:
        m.lathe(f,
                turned_profile({{0, 0},
                                {.33F, 0},
                                {.35F, .04F},
                                {.28F, .08F},
                                {.17F, .13F},
                                {.13F, .2F},
                                {.13F, .3F},
                                {.2F, .42F},
                                {.25F, .5F},
                                {.18F, .58F},
                                {.11F, .66F},
                                {.1F, .74F},
                                {.15F, .82F},
                                {.2F, .9F},
                                {.16F, .96F},
                                {.06F, 1.02F},
                                {.03F, 1.05F},
                                {0, 1.07F}}),
                facets);
        m.ball(f.moved({0, 0, 1.07F}), .03F, 12);
        break;
    case Piece::queen:
        m.lathe(f,
                turned_profile({{0, 0},
                                {.34F, 0},
                                {.36F, .04F},
                                {.28F, .09F},
                                {.17F, .14F},
                                {.14F, .24F},
                                {.14F, .5F},
                                {.23F, .6F},
                                {.18F, .68F},
                                {.26F, .8F},
                                {.3F, .9F},
                                {.26F, .96F},
                                {.17F, 1.F},
                                {0, 1.01F}}),
                facets);
        for (int k = 0; k < 5; ++k)
            m.ball(f.turned(static_cast<float>(k) * 2 * pi / 5).moved({.24F, 0, .99F}), .05F, 14);
        m.ball(f.moved({0, 0, 1.04F}), .07F, 14);
        break;
    case Piece::king:
        m.lathe(f,
                turned_profile({{0, 0},
                                {.34F, 0},
                                {.36F, .04F},
                                {.28F, .09F},
                                {.17F, .14F},
                                {.14F, .24F},
                                {.14F, .5F},
                                {.24F, .6F},
                                {.18F, .7F},
                                {.27F, .8F},
                                {.22F, .9F},
                                {.12F, .96F},
                                {0, .98F}}),
                facets);
        m.rod(f.at({0, 0, .95F}), f.at({0, 0, 1.25F}), .035F, 10);
        m.rod(f.at({-.12F, 0, 1.12F}), f.at({.12F, 0, 1.12F}), .03F, 10);
        break;
    case Piece::knight: {
        m.lathe(f,
                turned_profile({{0, 0},
                                {.33F, 0},
                                {.35F, .04F},
                                {.27F, .08F},
                                {.18F, .13F},
                                {.16F, .2F},
                                {.15F, .26F},
                                {0, .28F}}),
                facets);
        // The head and neck in side profile, counter-clockwise, extruded across the carving.
        m.prism(f.rolled(pi / 2).moved({0, 0, -.17F}),
                {{-.2F, .22F},
                 {.14F, .22F},
                 {.18F, .34F},
                 {.3F, .44F},
                 {.34F, .5F},
                 {.46F, .54F},
                 {.48F, .6F},
                 {.44F, .7F},
                 {.3F, .82F},
                 {.1F, .9F},
                 {.02F, .92F},
                 {-.06F, 1.1F},
                 {-.12F, .92F},
                 {-.14F, .86F},
                 {-.32F, .82F},
                 {-.3F, .7F},
                 {-.22F, .5F}},
                .34F, .03F);
        for (const float side : {-1.F, 1.F})
            m.use(eye).ball(Frame{f.at({.22F, side * .175F, .72F})}, .028F, 12);
        m.use(wood);
        break;
    }
    }
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 16;
    std::vector<Knot> k;
    for (std::size_t i = 0; i + 1 < tour.size(); ++i) {
        const auto &[c, r] = tour[i];
        k.push_back(at_uv((c - 3.5F) * cell, (r - 3.5F) * cell, height_of(r), 1.12F, .94F));
        if (c == 0 && r == 7) // the block after the gap has sunk
            k.push_back(at_uv(-3.5F * cell, (gap_from - 3.5F) * cell, height_of(6.4F), 1.12F)),
                k.push_back(at_uv(-3.5F * cell, (gap_to - 3.5F) * cell, height_of(4.45F), 1.12F));
    }
    auto &road =
        t.road("tour",
               Path::corners(k, true).graded({.keep = {{spot(0, (gap_from + gap_to) / 2), 1.1F}}}));
    const auto at = [&](float c, float r) { return road.path.where(spot(c, r)); };
    road.gap.set(at(0, gap_from), at(0, gap_to), 1);
    t.start = at(2.35F, 0);
    t.checkpoints = {at(6.2F, 0), at(6, 3.2F), at(6, 6), at(3, 6),
                     at(3, 3),    at(1, 6.1F), at(1, 3), at(0, 1)};
    t.fall = [](P2) { return table + .1F; };
    w.margin_y = 330;
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    sun(s, 28, 38, {2.7F, 2.15F, 1.5F}, rgb(0x54607a), rgb(0x8a7360), .06F);
    s.saturation = 1.04F, s.bloom = .15F;
    s.air = [](V p, V color) {
        return mix(color, rgb(0x6a4a34), .3F * smooth(9.F, 15.F, to_uv(flat(p)).y));
    };

    // ---- materials
    const auto wood = [](V light, V dark, int seed) {
        return [=](const Hit &h, Look &l) {
            const float grain = noise(h.p.x * 14.F + h.p.z * 2.F, h.p.y * 14.F, seed),
                        fine = noise(h.p.x * 110.F, h.p.y * 110.F + h.p.z * 9.F, seed + 1);
            l.color = mix(light, dark, grain) * (.94F + .1F * fine), l.mirror = .09F,
            l.rough = .16F, l.shine = .7F, l.shine_size = 45;
        };
    };
    const int maple = s.add(wood(rgb(0xe6bd82), rgb(0xc79355), 21)),
              walnut = s.add(wood(rgb(0x5e3c26), rgb(0x3a2316), 23)),
              eye = s.add(gloss(rgb(0x120a06), .2F, .6F, 30));
    const int mahogany = s.add(wood(rgb(0x7c3f26), rgb(0x54261a), 25)),
              felt = s.add(plain(rgb(0x2f5a44), .1F, 14)),
              brass = s.add(metal(rgb(0xd0a648), .25F, .15F)),
              black = s.add(plain(rgb(0x17171a), .1F)),
              ivory = s.add(gloss(rgb(0xf4eedc), .05F, .5F));
    const auto block_paint = [](bool pale) {
        return [pale](const Hit &h, Look &l) {
            const P2 q = to_uv(flat(h.p));
            const int c = static_cast<int>(std::floor(q.x / cell + 4)),
                      row = static_cast<int>(std::floor(q.y / cell + 4)), id = c * 8 + row;
            const bool top = h.n.z > .7F;
            const float turn = (id * 7) % 3 == 0 ? 1.F : 0.F,
                        along = top ? mix(q.x, q.y, turn) : q.x + q.y,
                        across = top ? mix(q.y, q.x, turn) + static_cast<float>(id)
                                     : h.p.z * 1.6F + static_cast<float>(id);
            const float ring = noise(along * .8F,
                                     across * 7 + 1.4F * noise(along * .5F, across * .8F, 31), 32),
                        fine = noise(along * 6, across * 90, 33);
            V color = pale ? mix(rgb(0xe2bd86), rgb(0xc4935a), ring)
                           : mix(rgb(0x6c472e), rgb(0x432a1b), ring);
            color = color * (.88F + .16F * fine) * (.9F + .16F * hash(id, 5, 34));
            const float x = std::abs(q.x / cell + 4 - static_cast<float>(c) - .5F),
                        y = std::abs(q.y / cell + 4 - static_cast<float>(row) - .5F),
                        rim_ = std::max(x, y);
            if (top && rim_ > .445F && rim_ < .457F)
                color = pale ? rgb(0x6c472e) : rgb(0xd9ae72); // an inlaid line
            l.color = color, l.mirror = top ? .07F : .02F, l.rough = .12F, l.shine = .5F,
            l.shine_size = 40;
        };
    };
    const std::array<int, 2> block{s.add(block_paint(false)), s.add(block_paint(true))};
    // ---- the blocks
    std::array<bool, 64> used{};
    std::array<std::vector<V>, 64> strand;
    for (float a = 0; a < path.length(); a += .04F) {
        const V p = path.at(a).p;
        const P2 q = to_uv(flat(p));
        const int c = std::clamp(static_cast<int>(std::floor(q.x / cell + 4)), 0, 7),
                  row = std::clamp(static_cast<int>(std::floor(q.y / cell + 4)), 0, 7);
        used[static_cast<std::size_t>(c * 8 + row)] = true,
                                              strand[static_cast<std::size_t>(c * 8 + row)]
                                                  .push_back(p);
    }
    std::array<float, 64> tops{};
    for (int c = 0; c < 8; ++c)
        for (int row = 0; row < 8; ++row) {
            const auto id = static_cast<std::size_t>(c * 8 + row);
            tops[id] = height_of(static_cast<float>(row)) + r(-.22F, .05F);
            const std::vector<V> &on = strand[id];
            const auto top = [&](float u, float v) {
                if (on.empty()) return tops[id];
                float best = 1e9F, z = 0;
                const P2 p = uv(u, v);
                for (const V &o : on)
                    if (const float d = dot(flat(o) - p, flat(o) - p); d < best) best = d, z = o.z;
                return z - .02F;
            };
            const float u0 = (static_cast<float>(c) - 4) * cell + .022F, u1 = u0 + cell - .044F;
            float v0 = (static_cast<float>(row) - 4) * cell + .022F, v1 = v0 + cell - .044F;
            if (c == 0 && row == 6) v0 = (gap_from - 3.5F) * cell;
            if (c == 0 && row == 5) v1 = (gap_to - 3.5F) * cell;
            const int n = on.empty() ? 1 : 14;
            m.use(block[static_cast<std::size_t>((c + row) & 1)]);
            const auto at = [&](int i, int j) {
                const float u = mix(u0, u1, static_cast<float>(i) / static_cast<float>(n)),
                            v = mix(v0, v1, static_cast<float>(j) / static_cast<float>(n));
                return lift(uv(u, v), top(u, v));
            };
            const auto down = [](V p) { return V{p.x, p.y, table}; };
            for (int i = 0; i < n; ++i) {
                for (int j = 0; j < n; ++j)
                    m.flat({at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)});
                m.flat({down(at(i, 0)), down(at(i + 1, 0)), at(i + 1, 0), at(i, 0)}),
                    m.flat({at(i, n), at(i + 1, n), down(at(i + 1, n)), down(at(i, n))});
                m.flat({at(0, i), at(0, i + 1), down(at(0, i + 1)), down(at(0, i))}),
                    m.flat({down(at(n, i)), down(at(n, i + 1)), at(n, i + 1), at(n, i)});
            }
            if (row == 0)
                letters(m,
                        facing((at(0, 0) + at(n, 0)) * .5F - V{0, 0, .4F} + lift(uv(0, -.012F), 0),
                               uv_yaw + pi / 2),
                        std::string(1, static_cast<char>('A' + c)), .28F, brass, .5F, .012F);
        }

    // ---- the road: squares of cream and green marble with a brass border
    const int marble = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const int c = static_cast<int>(std::floor(q.x / cell + 4)),
                  row = static_cast<int>(std::floor(q.y / cell + 4));
        const float warp = fbm(q.x * 1.7F, q.y * 1.7F, 5, 41),
                    vein = std::abs(fract(q.x * .8F + q.y * .5F + warp * 3.2F + hash(c, row, 42)) -
                                    .5F),
                    fine = noise(q.x * 60, q.y * 60, 43);
        V color = (c + row) & 1 ? mix(rgb(0xe9e0cc), rgb(0xcfc1a6), warp)
                                : mix(rgb(0x2f6a52), rgb(0x163f32), warp);
        color = mix(color, (c + row) & 1 ? rgb(0x9a8468) : rgb(0xa9cdb4),
                    .55F * smooth(.05F, .0F, vein));
        const float edge = h.t.z / 2 - std::abs(h.t.y);
        color = color * (.95F + .08F * fine) *
                (1 - .12F * smooth(.1F, .03F, std::abs(std::abs(h.t.y) - .16F)));
        if (edge < .075F && edge > .045F) color = rgb(0xc99a3c), l.mirror = .2F;
        l.color = color, l.mirror += .08F, l.rough = .06F, l.shine = .9F, l.shine_size = 90;
    });
    pave(m, road, marble, {.lift = .004F, .thick = .05F});
    // Pawns stand along it: white ones on the left, black ones on the right.
    for (const auto &wall : t.walls) {
        sweep(m.use(brass), beside(wall, .06F),
              {{-.045F, -.03F}, {-.045F, .014F}, {.045F, .014F}, {.045F, -.03F}}, false);
        every(beside(wall, .06F), .15F, [&](const Frame &f, int) {
            const V p = f.o;
            const float z = p.z;
            const bool left = path.nearest(flat(p), 2.F, &z).side > 0;
            m.use(left ? maple : walnut)
                .lathe(place(p + V{0, 0, .012F}).sized(V{.15F, .15F, .15F}),
                       {{.3F, 0},
                        {.31F, .07F},
                        {.16F, .16F},
                        {.11F, .4F},
                        {.2F, .52F},
                        {.1F, .58F},
                        {.19F, .72F},
                        {.18F, .86F},
                        {0, .97F}},
                       14);
        });
    }

    // ---- the game
    const auto row_z = [](float row) { return height_of(row); };
    const auto stand = [&](int c, int row, Piece kind, bool white, float want, float yaw) {
        const auto id = static_cast<std::size_t>(c * 8 + row);
        float high = want;
        for (int back = row + 1; back < 8; ++back)
            if (used[static_cast<std::size_t>(c * 8 + back)]) {
                high = std::min(high, (static_cast<float>(back - row) * cell - .62F - .26F * want) /
                                              2.75F +
                                          row_z(static_cast<float>(back)) - tops[id]);
                break;
            }
        const V foot =
            lift(spot(static_cast<float>(c), static_cast<float>(row) - (high < want ? .12F : 0.F)),
                 tops[id]);
        m.use(felt).cylinder(place(foot, 0, high), .345F, .02F, 32),
            piece(m, place(foot + V{0, 0, .02F * high}, yaw, high), kind, white ? maple : walnut,
                  eye);
    };
    const float away = uv_yaw + pi / 2, near = uv_yaw - pi / 2;
    stand(5, 4, Piece::king, false, 1.45F, near), stand(5, 2, Piece::queen, true, 1.25F, away),
        stand(2, 1, Piece::rook, true, 1.2F, away), stand(2, 6, Piece::queen, false, 1.5F, near),
        stand(6, 7, Piece::rook, false, 1.35F, near),
        stand(7, 7, Piece::knight, false, 1.35F, near + .5F),
        stand(4, 6, Piece::bishop, false, 1.F, near), stand(2, 7, Piece::pawn, false, .9F, 0);
    for (const auto &[c, row, white] : {std::tuple{1, 1, true},
                                        {4, 0, true},
                                        {2, 2, true},
                                        {4, 2, true},
                                        {3, 2, true},
                                        {7, 3, true},
                                        {3, 4, false},
                                        {0, 3, true},
                                        {6, 5, false},
                                        {5, 5, false},
                                        {7, 5, false},
                                        {6, 1, true},
                                        {2, 4, false}})
        if (!used[static_cast<std::size_t>(c * 8 + row)])
            stand(c, row, Piece::pawn, white, .95F, 0);

    // ---- the table
    const int oak = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float plank = std::floor((q.y + 60) / 2.3F), x = q.x + plank * 3.7F,
                    ring = noise(x * .35F, q.y * 3.2F + 1.8F * noise(x * .25F, q.y * .5F, 51), 52),
                    fine = noise(x * 5, q.y * 70, 53);
        l.color = mix(rgb(0x8a5a36), rgb(0x5c3820), ring) * (.86F + .18F * fine) *
                  (.92F + .12F * hash(static_cast<int>(plank), 1, 54));
        if (to_line(q.y + 60, 2.3F) < .012F) l.color = l.color * .35F;
        l.mirror = .07F, l.rough = .14F, l.shine = .5F, l.shine_size = 40;
    });
    m.use(oak).flat({{-34, -34, table}, {34, -34, table}, {34, 34, table}, {-34, 34, table}});
    const Frame flat_ = place({0, 0, table}, uv_yaw);
    const float in = 4 * cell + .12F, out = in + .42F;
    for (int side = 0; side < 4; ++side) {
        const Frame f = flat_.turned(static_cast<float>(side) * pi / 2);
        m.use(mahogany).prism(Frame{f.at({-out, -in, 0}), f.y * -1.F, f.z, f.x * 1.F},
                              {{0, 0},
                               {out - in, 0},
                               {out - in, .1F},
                               {out - in - .06F, .16F},
                               {.05F, .16F},
                               {0, .12F}},
                              2 * out, .0F);
    }
    // Books behind the board, tall enough to be seen above it.
    const auto book = [&](V foot, float yaw, V size, V color, const std::string &title) {
        const Frame f = place(foot, yaw);
        const int cloth = s.add([color](const Hit &h, Look &l) {
            l.color = color * (.84F + .22F * noise(h.p * 60.F, 61)) *
                      (.9F + .16F * fbm(h.p * 2.F, 3, 62)),
            l.shine = .25F;
        }),
                  pages = s.add([](const Hit &h, Look &l) {
                      l.color = rgb(0xeadfc4) *
                                (.78F + .24F * noise(h.p.z * 260, h.p.x * 2 + h.p.y * 2, 63));
                  });
        m.use(cloth).box(f, {size.x, size.y, .03F}),
            m.box(f.moved({0, 0, size.z - .03F}), {size.x, size.y, .03F}),
            m.use(pages).box(f.moved({0, .02F, .03F}),
                             {size.x - .08F, size.y - .08F, size.z - .06F});
        m.use(cloth).block(f.moved({0, -size.y / 2 + .03F, 0}), {size.x, .08F, size.z}, .02F);
        for (const float x : {-.44F, -.4F, .4F, .44F})
            m.use(brass).box(f.moved({x * size.x, -size.y / 2 - .012F, 0}), {.02F, .012F, size.z});
        const float high =
            std::min(size.z * .56F, size.x * .7F / std::max(.1F, text_width(title, 1.F)));
        letters(m, facing(f.at({0, -size.y / 2 - .014F, size.z / 2 - high / 2}), yaw + pi / 2),
                title, high, brass, .5F, .006F);
    };
    struct Pile {
        float u, v;
        std::vector<std::pair<std::string, V>> books;
    };
    const std::vector<Pile> piles{{-6.3F,
                                   9.7F,
                                   {{"RULES", rgb(0x2c4a6a)},
                                    {"MY LIFE AS A ROOK", rgb(0x7a2c2c)},
                                    {"PAWN STORMS", rgb(0x2f5a3a)},
                                    {"CASTLING", rgb(0x8a6a2a)},
                                    {"TEMPO", rgb(0x4a2c5a)},
                                    {"KNIGHTS ON TOUR", rgb(0x7a2c2c)}}},
                                  {-1.9F,
                                   9.9F,
                                   {{"HANDBOOK", rgb(0x5a3a22)},
                                    {"SIXTY-FOUR SQUARES", rgb(0x2c4a6a)},
                                    {"GAMBITS", rgb(0x7a4a1c)},
                                    {"OPENINGS", rgb(0x2f5a3a)},
                                    {"MIDDLE GAME", rgb(0x2c4a6a)}}},
                                  {2.6F,
                                   9.8F,
                                   {{"PINS AND FORKS", rgb(0x7a2c2c)},
                                    {"ZUGZWANG", rgb(0x2a2a30)},
                                    {"EN PASSANT", rgb(0x5a2c4a)},
                                    {"SACRIFICES", rgb(0x8a3a1c)},
                                    {"ENDGAMES", rgb(0x2f5a3a)},
                                    {"DRAWS", rgb(0x6a6a5a)},
                                    {"BLITZ", rgb(0x8a6a2a)}}},
                                  {7.F,
                                   9.9F,
                                   {{"BISHOPS", rgb(0x2c4a6a)},
                                    {"HOW TO LOSE", rgb(0x2a2a30)},
                                    {"STALEMATE", rgb(0x4a5a5a)},
                                    {"CHECK", rgb(0x7a2c2c)},
                                    {"MATE IN TWO", rgb(0x2f5a3a)}}}};
    std::vector<V> tops_of;
    for (const auto &pile : piles) {
        float z = table;
        for (const auto &[title, color] : pile.books) {
            const float high = r(.32F, .5F);
            book(lift(uv(pile.u + r(-.15F, .15F), pile.v + r(-.1F, .1F)), z),
                 uv_yaw + r(-.07F, .07F), {r(3.3F, 3.9F), 2.F, high}, color, title),
                z += high;
        }
        tops_of.push_back(lift(uv(pile.u, pile.v), z));
    }
    // Taken pieces stand on the books.
    const std::array<Piece, 6> taken{Piece::knight, Piece::bishop, Piece::pawn,
                                     Piece::rook,   Piece::pawn,   Piece::knight};
    for (std::size_t i = 0; i < taken.size(); ++i) {
        const V p = tops_of[i % 4] + lift(uv(i < 4 ? -.9F : .7F, -.3F), 0);
        piece(m, place(p, near + r(-.6F, .6F), taken[i] == Piece::pawn ? .75F : 1.F), taken[i],
              i % 2 ? maple : walnut, eye);
    }
    // A banker's lamp.
    {
        const Frame f = place(tops_of[1] + lift(uv(.75F, .2F), 0), uv_yaw);
        const int shade = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0x1f6a48), l.mirror = .12F, l.shine = 1.F, l.shine_size = 60,
            l.glow = V{.05F, .2F, .1F} * (.4F + .5F * h.n.z);
        }),
                  bulb = s.add(glowing({1.F, .82F, .5F}, 2.5F));
        m.use(brass).lathe(
            f, {{.3F, 0}, {.3F, .04F}, {.1F, .09F}, {.03F, .12F}, {.03F, .8F}, {0, .8F}}, 28);
        std::vector<P2> arc;
        for (int i = 0; i <= 10; ++i) {
            const float a = pi * static_cast<float>(i) / 10;
            arc.push_back({.24F * std::cos(a), .72F + .2F * std::sin(a)});
        }
        m.use(shade);
        for (std::size_t i = 1; i < arc.size(); ++i) {
            const auto q = [&](std::size_t j, float x) { return f.at({x, arc[j].x, arc[j].y}); };
            m.flat({q(i, -.55F), q(i - 1, -.55F), q(i - 1, .55F), q(i, .55F)}),
                m.flat({q(i, .55F), q(i - 1, .55F), q(i - 1, -.55F), q(i, -.55F)});
        }
        m.use(bulb).rod(f.at({-.4F, 0, .76F}), f.at({.4F, 0, .76F}), .04F, 10);
        s.lights.push_back({f.at({0, -.2F, .66F}), V{1.F, .72F, .4F} * 1.6F, 5.F, .1F});
    }
    // The clock, with two dials and a button up.
    {
        const Frame f = place(lift(uv(-4.7F, -9.75F), table), uv_yaw - .06F);
        m.use(mahogany).block(f.moved({0, 0, 0}), {2.5F, .6F, .82F}, .05F),
            m.use(brass).box(f.moved({0, 0, -.0F}), {2.6F, .68F, .05F});
        const auto dial = [&](float x, float hour, float minute) {
            const int face = s.add([hour, minute](const Hit &h, Look &l) {
                const float d = length(P2{h.t.x, h.t.y}), a = std::atan2(h.t.x, h.t.y);
                l.color = d > .93F ? rgb(0xc99a3c) : rgb(0xf6f0dc), l.shine = .6F;
                if (d < .88F && d > (to_line(a, pi / 2) < .1F ? .66F : .76F) &&
                    to_line(a, pi / 6) < .05F)
                    l.color = rgb(0x20242a);
                const auto hand = [&](float turn, float reach, float wide) {
                    const P2 way = polar(turn * 2 * pi);
                    const P2 p{h.t.y, h.t.x};
                    return dot(p, way) > -.1F && dot(p, way) < reach &&
                           std::abs(cross(way, p)) < wide;
                };
                if (hand(hour, .5F, .055F) || hand(minute, .76F, .035F)) l.color = rgb(0x20242a);
                if (d < .07F || (std::abs(h.t.x + .16F) < .1F && h.t.y > .62F && h.t.y < .8F))
                    l.color = rgb(0xc8302a);
            });
            std::vector<V> ring, tex;
            for (int k = 0; k < 40; ++k) {
                const P2 d = polar(static_cast<float>(k) * 2 * pi / 40);
                ring.push_back(f.at({x + d.x * .33F, -.305F, .42F + d.y * .33F})),
                    tex.push_back({d.x, d.y, 0});
            }
            m.use(face).flat(ring, tex);
        };
        dial(-.62F, .96F, .93F), dial(.62F, .9F, .55F);
        m.use(brass).cylinder(f.moved({-.62F, 0, .82F}), .1F, .12F, 24),
            m.cylinder(f.moved({.62F, 0, .82F}), .1F, .04F, 24);
    }
    // Fallen pieces, a score sheet and a pencil.
    const auto lying = [&](float u, float v, float yaw, Piece kind, bool white, float scale) {
        piece(m, place(lift(uv(u, v), table + .3F * scale), yaw, scale).rolled(pi / 2 + .06F), kind,
              white ? maple : walnut, eye);
    };
    lying(1.9F, -9.8F, .45F, Piece::king, true, 1.7F),
        lying(4.4F, -9.2F, 1.5F, Piece::pawn, false, .9F),
        lying(6.2F, -9.8F, .2F, Piece::rook, false, 1.1F),
        lying(-7.9F, -9.F, 2.6F, Piece::pawn, true, .9F),
        lying(-9.6F, 2.6F, 2.F, Piece::bishop, true, 1.2F),
        lying(9.8F, -2.6F, .9F, Piece::pawn, false, .95F);
    for (const auto &[u, v, kind, white, size] : {std::tuple{9.5F, 4.4F, Piece::queen, true, 1.3F},
                                                  {9.9F, 1.6F, Piece::rook, true, 1.1F},
                                                  {9.3F, .2F, Piece::pawn, true, .85F},
                                                  {-9.5F, 5.2F, Piece::knight, true, 1.25F},
                                                  {-9.F, 3.7F, Piece::pawn, true, .85F},
                                                  {8.6F, -9.F, Piece::pawn, true, .85F}})
        piece(m, place(lift(uv(u, v), table), r(0, 6.3F), size), kind, white ? maple : walnut, eye);
    {
        const int paper = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0xf0e8d2) * (.95F + .06F * noise(h.p * 30.F, 71));
            const float x = h.t.x, y = h.t.y;
            if (to_line(y, .16F) < .006F || std::abs(x) < .008F) l.color = rgb(0x8aa0b8);
            const int row = static_cast<int>(std::floor(y / .16F));
            const float in_row = fract(y / .16F),
                        scribble =
                            std::sin(x * 46 + 3 * std::sin(x * 17 + static_cast<float>(row))) *
                                .22F +
                            .5F;
            if (std::abs(in_row - scribble) < .12F && std::abs(std::abs(x) - .4F) < .26F &&
                hash(row, x > 0, 72) > .15F && y < .7F)
                l.color = rgb(0x2a3a6a);
        });
        const Frame f = place(lift(uv(-9.9F, -2.6F), table + .008F), uv_yaw + .2F);
        m.use(paper).flat(
            std::vector<V>{f.at({-.8F, -1.5F, 0}), f.at({.8F, -1.5F, 0}), f.at({.8F, 1.5F, 0}),
                           f.at({-.8F, 1.5F, 0})},
            std::vector<V>{{-.8F, -1.5F, 0}, {.8F, -1.5F, 0}, {.8F, 1.5F, 0}, {-.8F, 1.5F, 0}});
        const int yellow = s.add(gloss(rgb(0xe0ae2c), .04F, .5F));
        m.use(yellow).rod(f.at({-.5F, -1.1F, .05F}), f.at({.65F, .5F, .05F}), .045F, 6),
            m.use(maple).rod(f.at({.65F, .5F, .05F}), f.at({.74F, .625F, .05F}), .03F, 8);
    }
    {
        const int cup = s.add(gloss(rgb(0xf0ece2), .08F, .9F)),
                  coffee = s.add(gloss(rgb(0x2a160c), .15F, 1.F));
        const Frame f = place(lift(uv(9.9F, -5.6F), table));
        m.use(cup).lathe(f, {{.5F, 0}, {.95F, .1F}, {.97F, .12F}, {.5F, .04F}, {.0F, .04F}}, 40),
            m.lathe(f, {{.3F, .05F}, {.42F, .12F}, {.58F, .55F}, {.55F, .55F}, {.4F, .16F}}, 40),
            m.use(coffee).lathe(f, {{.53F, .47F}, {0, .47F}}, 40),
            m.use(cup).torus(f.moved({.62F, 0, .32F}).rolled(pi / 2), .15F, .04F, 24, 10);
    }
    start_gantry(w, {.post = brass, .board = mahogany, .checks = checker(w), .lamp = black});
    mark(w, road, black,
         {.paint = rgb(0xd98a1e), .board = rgb(0xe9dfc8), .stripes = rgb(0x4a2a1c), .wear = .05F});
    start_marks(w, ivory, checker(w));
    paint_records(w);
}

const Register add{{8, "checkmate", "Checkmate", "A chess board come apart",
                    "Sixty-four blocks at different heights, and the road crosses them like a "
                    "knight: two squares on, one to the side. One block has slipped out of line.",
                    4, "twenty-seven right angles, climbs and drops from block to block, one gap",
                    layout, dress}};

} // namespace
} // namespace studio

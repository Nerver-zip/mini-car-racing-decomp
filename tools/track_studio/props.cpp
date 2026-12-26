#include "props.hpp"

namespace studio {

// ---- vehicles -------------------------------------------------------------------

CarParts car_parts(Work &work, bool lights_on) {
    Scene &s = work.scene;
    CarParts p;
    p.glass = s.add(gloss(rgb(0x18222c), .25F, .9F, 90));
    p.tyre = s.add(plain(rgb(0x1b1b1d)));
    p.trim = s.add(plain(rgb(0x2b2d31)));
    p.pale = s.add(gloss(rgb(0xe6e3da), .06F));
    p.lamp = lights_on ? s.add(glowing({1, .95F, .8F}, 5)) : s.add(gloss(rgb(0xf3f1e6), .2F));
    p.tail = lights_on ? s.add(glowing({1, .06F, .03F}, 3)) : s.add(gloss(rgb(0xa81c18), .1F));
    return p;
}

void vehicle(Mesh &mesh, const Frame &where, Vehicle kind, int body, const CarParts &parts,
             float scale) {
    const Frame f = where.sized(scale);
    const auto wheels = [&](std::initializer_list<float> xs, float half, float radius) {
        for (const float x : xs)
            for (const float side : {-1.F, 1.F}) {
                const Frame w{f.at({x, side * half, radius}), f.x, f.z * -side, f.y * side};
                mesh.use(parts.tyre), mesh.cylinder(w.moved({0, 0, -.018F}), radius, .024F, 16);
                mesh.use(parts.pale),
                    mesh.cylinder(w.moved({0, 0, .006F}), radius * .55F, .003F, 10);
            }
    };
    // A body as a side view, drawn across the car, with a slightly narrower top.
    const auto shell = [&](std::initializer_list<P2> outline, float half, float bevel,
                           int material) {
        mesh.use(material);
        const std::vector<P2> side(outline);
        mesh.prism({f.at({0, half, 0}), f.x, f.z, -f.y}, side, 2 * half, bevel);
    };
    const auto lamps = [&](float front, float back, float half, float z) {
        for (const float side : {-1.F, 1.F}) {
            mesh.use(parts.lamp), mesh.box(f, {front - .004F, side * half - .016F, z},
                                           {front + .004F, side * half + .016F, z + .018F});
            mesh.use(parts.tail), mesh.box(f, {back - .004F, side * half - .016F, z},
                                           {back + .004F, side * half + .016F, z + .016F});
        }
    };
    switch (kind) {
    case Vehicle::saloon:
        shell({{-.2F, .025F},
               {.2F, .025F},
               {.205F, .06F},
               {.19F, .078F},
               {.1F, .09F},
               {-.13F, .092F},
               {-.2F, .085F}},
              .088F, .012F, body);
        shell({{-.14F, .088F}, {.09F, .088F}, {.035F, .135F}, {-.085F, .138F}}, .076F, .008F,
              parts.glass);
        mesh.use(body), mesh.block(f.moved({-.027F, 0, .132F}), {.125F, .142F, .009F}, .004F);
        wheels({-.125F, .125F}, .078F, .034F), lamps(.202F, -.2F, .06F, .055F);
        break;
    case Vehicle::sports:
        shell({{-.2F, .02F},
               {.21F, .02F},
               {.215F, .04F},
               {.13F, .07F},
               {-.17F, .08F},
               {-.205F, .075F}},
              .092F, .014F, body);
        shell({{-.13F, .076F}, {.08F, .068F}, {.0F, .108F}, {-.07F, .11F}}, .07F, .01F,
              parts.glass);
        mesh.use(parts.trim), mesh.box(f, {-.2F, -.09F, .1F}, {-.17F, .09F, .107F}),
            mesh.box(f, {-.19F, -.06F, .07F}, {-.18F, -.05F, .1F}),
            mesh.box(f, {-.19F, .05F, .07F}, {-.18F, .06F, .1F});
        wheels({-.13F, .13F}, .083F, .034F), lamps(.212F, -.204F, .066F, .042F);
        break;
    case Vehicle::van:
        shell({{-.22F, .025F},
               {.22F, .025F},
               {.225F, .08F},
               {.17F, .1F},
               {.12F, .19F},
               {-.21F, .195F},
               {-.222F, .18F}},
              .095F, .014F, body);
        shell({{.02F, .115F}, {.15F, .115F}, {.12F, .172F}, {.02F, .172F}}, .0965F, .002F,
              parts.glass);
        wheels({-.14F, .14F}, .084F, .035F), lamps(.222F, -.22F, .07F, .06F);
        break;
    case Vehicle::pickup:
        shell({{-.22F, .035F}, {.21F, .035F}, {.215F, .075F}, {.2F, .095F}, {-.22F, .095F}}, .092F,
              .01F, body);
        shell({{-.03F, .095F}, {.12F, .095F}, {.07F, .15F}, {-.02F, .153F}}, .08F, .008F,
              parts.glass);
        mesh.use(body), mesh.block(f.moved({.025F, 0, .148F}), {.1F, .15F, .009F}, .004F);
        mesh.use(parts.trim), mesh.box(f, {-.205F, -.07F, .094F}, {-.045F, .07F, .097F});
        mesh.use(body), mesh.box(f, {-.22F, -.092F, .09F}, {-.04F, -.078F, .115F}),
            mesh.box(f, {-.22F, .078F, .09F}, {-.04F, .092F, .115F}),
            mesh.box(f, {-.22F, -.09F, .09F}, {-.208F, .09F, .115F});
        wheels({-.14F, .135F}, .083F, .037F), lamps(.212F, -.22F, .066F, .06F);
        break;
    case Vehicle::bus:
        shell({{-.45F, .03F},
               {.45F, .03F},
               {.455F, .24F},
               {.43F, .262F},
               {-.44F, .265F},
               {-.455F, .24F}},
              .11F, .014F, body);
        shell({{-.42F, .13F}, {.452F, .13F}, {.452F, .215F}, {-.42F, .215F}}, .1115F, .002F,
              parts.glass);
        wheels({-.28F, .3F}, .1F, .042F), lamps(.455F, -.452F, .08F, .06F);
        break;
    case Vehicle::truck:
        shell({{.23F, .04F}, {.46F, .04F}, {.465F, .12F}, {.43F, .235F}, {.24F, .24F}}, .105F,
              .014F, body);
        shell({{.33F, .135F}, {.46F, .13F}, {.432F, .215F}, {.33F, .215F}}, .107F, .002F,
              parts.glass);
        mesh.use(parts.trim), mesh.box(f, {-.46F, -.07F, .05F}, {.4F, .07F, .08F});
        mesh.use(parts.pale), mesh.block(f.moved({-.13F, 0, .08F}), {.68F, .225F, .24F}, .008F);
        wheels({-.36F, -.26F, .34F}, .095F, .042F), lamps(.464F, -.468F, .075F, .07F);
        break;
    }
}

// ---- buildings ------------------------------------------------------------------

Paint windows(const Windows &w) {
    return [w](const Hit &h, Look &l) {
        l.color = w.wall * (.86F + .2F * fbm(h.t.x * 2.F + h.t.y * 3.F, h.t.z * 3.F, 3,
                                             static_cast<std::uint32_t>(w.seed)));
        if (std::abs(h.g.z) > .7F) return;
        // Boxes have their texture places in local units: the side that runs
        // along x keeps y constant. Both together tell the column.
        const float across = h.t.x + h.t.y;
        const float column = std::floor(across / w.width), row = std::floor(h.t.z / w.height);
        const float fx = std::abs(fract(across / w.width) - .5F),
                    fz = std::abs(fract(h.t.z / w.height) - .5F);
        if (fx > w.fill_x / 2 || fz > w.fill_y / 2 || row < 0) {
            l.color = l.color * (fz > w.fill_y / 2 + .1F ? .92F : 1.F);
            return;
        }
        const int c = static_cast<int>(column), r = static_cast<int>(row);
        l.color = w.pane, l.mirror = w.mirror, l.shine = .5F;
        const float dice = hash(c, r, w.seed);
        if (dice < w.share)
            l.glow = w.lit * (w.strength * (.45F + .75F * hash(c, r, w.seed + 7)) *
                              (.75F + .5F * (fz + .5F)));
    };
}

void tower(Mesh &mesh, const Frame &f, V size, const Tower &look, Random &random) {
    mesh.use(look.wall),
        mesh.box(f, {-size.x / 2, -size.y / 2, 0}, {size.x / 2, size.y / 2, size.z});
    mesh.use(look.roof), mesh.box(f, {-size.x / 2 + .02F, -size.y / 2 + .02F, size.z},
                                  {size.x / 2 - .02F, size.y / 2 - .02F, size.z + .004F});
    mesh.use(look.detail);
    const float t = .025F, h = size.z + look.parapet;
    mesh.box(f, {-size.x / 2 - .01F, -size.y / 2 - .01F, size.z - .02F},
             {size.x / 2 + .01F, -size.y / 2 + t, h}),
        mesh.box(f, {-size.x / 2 - .01F, size.y / 2 - t, size.z - .02F},
                 {size.x / 2 + .01F, size.y / 2 + .01F, h});
    mesh.box(f, {-size.x / 2 - .01F, -size.y / 2, size.z - .02F}, {-size.x / 2 + t, size.y / 2, h}),
        mesh.box(f, {size.x / 2 - t, -size.y / 2, size.z - .02F},
                 {size.x / 2 + .01F, size.y / 2, h});
    for (int i = 0; i < look.things; ++i) {
        const Frame g =
            f.moved({random(-.32F, .32F) * size.x, random(-.32F, .32F) * size.y, size.z});
        switch (random.pick(4)) {
        case 0: mesh.use(look.detail), mesh.block(g, {.16F, .12F, .08F}, .008F); break;
        case 1:
            mesh.use(look.roof), mesh.cylinder(g.moved({0, 0, .05F}), .07F, .12F, 16),
                mesh.cylinder(g.moved({0, 0, .17F}), .078F, .04F, 16, .01F);
            break;
        case 2: mesh.use(look.detail), mesh.block(g, {.22F, .16F, .13F}, .006F); break;
        default:
            mesh.use(look.detail), mesh.rod(g.o, g.at({0, 0, .3F}), .005F),
                mesh.rod(g.at({-.04F, 0, .24F}), g.at({.04F, 0, .24F}), .003F);
        }
    }
}

Paint tiles(V color, float width, float row) {
    return [=](const Hit &h, Look &l) {
        const float r = std::floor(h.t.y / row), shift = std::fmod(std::abs(r), 2.F) * width / 2;
        l.color = color *
                  (.68F + .5F * hash(static_cast<int>(std::floor((h.t.x + shift) / width)),
                                     static_cast<int>(r))) *
                  (fract(h.t.y / row) < .16F ? .55F : 1.F);
    };
}

void house(Mesh &m, const Frame &f, V size, int wall, int roof, int window, int trim, float pitch,
           float eave) {
    m.use(wall), m.box(f, {-size.x / 2, -size.y / 2, -.4F}, {size.x / 2, size.y / 2, size.z});
    const float top = size.z + size.y * pitch;
    m.use(roof);
    for (const float side : {-1.F, 1.F}) {
        const std::array<V, 4> c{
            f.at({side * (size.x / 2 + eave), side * (size.y / 2 + eave), size.z - eave * .8F}),
            f.at({side * (size.x / 2 + eave), 0, top}), f.at({-side * (size.x / 2 + eave), 0, top}),
            f.at({-side * (size.x / 2 + eave), side * (size.y / 2 + eave), size.z - eave * .8F})};
        const std::array<V, 4> x{V{size.x, 0, 0}, V{size.x, size.y * .66F, 0},
                                 V{0, size.y * .66F, 0}, V{0, 0, 0}};
        m.flat(c, x);
    }
    m.use(wall);
    m.flat({f.at({size.x / 2, -size.y / 2, size.z}), f.at({size.x / 2, size.y / 2, size.z}),
            f.at({size.x / 2, 0, top - .01F})});
    m.flat({f.at({-size.x / 2, size.y / 2, size.z}), f.at({-size.x / 2, -size.y / 2, size.z}),
            f.at({-size.x / 2, 0, top - .01F})});
    m.use(window);
    for (float z = .1F; z + .1F < size.z; z += .2F) {
        for (float x = -size.x / 2 + .1F; x < size.x / 2 - .06F; x += .17F)
            m.box(f, {x, -size.y / 2 - .006F, z}, {x + .07F, size.y / 2 + .006F, z + .1F});
        for (float y = -size.y / 2 + .1F; y < size.y / 2 - .06F; y += .17F)
            m.box(f, {-size.x / 2 - .006F, y, z}, {size.x / 2 + .006F, y + .07F, z + .1F});
    }
    m.use(trim), m.box(f.moved({size.x * .25F, size.y * .2F, size.z}), {-.03F, -.03F, 0},
                       {.03F, .03F, size.y * (pitch + .03F)});
}

// ---- people and cargo -------------------------------------------------------------

Folk folk(Work &work) {
    Folk f;
    for (const int c :
         {0xc8352e, 0x2f64ae, 0xf0c33c, 0x3d8f55, 0xf0ece2, 0x7c4a9c, 0xe67e2e, 0x2f3338, 0x4bb3c4})
        f.cloth.push_back(work.scene.add(plain(rgb(c), .05F)));
    for (const int c : {0xe8b896, 0xc68863, 0x8b5a3c, 0xf1cdb0})
        f.skin.push_back(work.scene.add(plain(rgb(c), .03F)));
    f.hair = work.scene.add(plain(rgb(0x3a2a20), .05F));
    return f;
}

void person(Mesh &mesh, const Frame &where, const Folk &look, Random &random, bool cheering,
            float scale) {
    const Frame f = where.sized(scale);
    const int
        shirt =
            look.cloth[static_cast<std::size_t>(random.pick(static_cast<int>(look.cloth.size())))],
        trousers =
            look.cloth[static_cast<std::size_t>(random.pick(static_cast<int>(look.cloth.size())))];
    const int skin =
        look.skin[static_cast<std::size_t>(random.pick(static_cast<int>(look.skin.size())))];
    mesh.use(trousers), mesh.rod(f.at({0, .012F, 0}), f.at({0, .01F, .06F}), .011F, 6),
        mesh.rod(f.at({0, -.012F, 0}), f.at({0, -.01F, .06F}), .011F, 6);
    mesh.use(shirt), mesh.lathe(f.moved({0, 0, .055F}),
                                {{.018F, 0}, {.024F, .02F}, {.026F, .05F}, {.01F, .064F}}, 8);
    mesh.use(skin), mesh.ball(f.moved({0, 0, .137F}), .018F, 8);
    mesh.use(look.hair),
        mesh.lathe(f.moved({0, 0, .137F}), {{.0195F, 0}, {.017F, .012F}, {0, .021F}}, 8);
    mesh.use(shirt);
    for (const float side : {-1.F, 1.F}) {
        const float up = cheering ? random(.0F, .06F) : -.045F;
        mesh.rod(f.at({0, side * .026F, .108F}),
                 f.at({cheering ? .01F : .006F, side * .04F, .108F + up}), .007F, 5);
    }
}

Paint corrugated(V color, float step, float rust) {
    return [=](const Hit &h, Look &l) {
        const float across = std::abs(h.g.z) > .7F ? h.t.x : h.t.x + h.t.y,
                    wave = std::cos(across / step * 2 * pi);
        l.color = color * (.84F + .2F * wave);
        const float bad = fbm(h.t.x * 6 + h.t.y * 4, h.t.z * 7 + h.t.y * 3, 4,
                              static_cast<std::uint32_t>(h.object));
        l.color = mix(l.color, rgb(0x6d3c22) * .8F, rust * smooth(.56F, .72F, bad));
        l.shine = .15F;
    };
}

void container(Mesh &mesh, const Frame &where, int side, int frame_, float scale) {
    const Frame f = where.sized(scale);
    constexpr float x = .31F, y = .12F, z = .25F, e = .008F;
    mesh.use(side), mesh.box(f, {-x + e, -y + .004F, .01F}, {x - e, y - .004F, z - .004F});
    mesh.use(frame_);
    for (const float sx : {-1.F, 1.F})
        for (const float sy : {-1.F, 1.F})
            mesh.box(f, {sx * x - (sx > 0 ? e * 2 : 0), sy * y - (sy > 0 ? e * 2 : 0), 0},
                     {sx * x + (sx > 0 ? 0 : e * 2), sy * y + (sy > 0 ? 0 : e * 2), z});
    for (const float h : {0.F, z - e * 1.5F}) {
        mesh.box(f, {-x, -y, h}, {x, -y + e, h + e * 1.5F}),
            mesh.box(f, {-x, y - e, h}, {x, y, h + e * 1.5F});
        mesh.box(f, {-x, -y, h}, {-x + e, y, h + e * 1.5F}),
            mesh.box(f, {x - e, -y, h}, {x, y, h + e * 1.5F});
    }
    for (const float py : {-.075F, -.025F, .025F, .075F})
        mesh.box(f, {x - .004F, py - .003F, .02F}, {x + .003F, py + .003F, z - .02F});
}

void crate(Mesh &mesh, const Frame &f, float size, int wood, int edge) {
    const float h = size / 2, e = size * .1F, o = size * .02F;
    mesh.use(wood), mesh.box(f, {-h, -h, 0}, {h, h, size});
    mesh.use(edge);
    for (const float a : {-1.F, 1.F})
        for (const float b : {-1.F, 1.F}) {
            mesh.box(f, {a > 0 ? h - e : -h - o, b > 0 ? h - e : -h - o, -o},
                     {a > 0 ? h + o : -h + e, b > 0 ? h + o : -h + e, size + o});
            mesh.box(f, {-h, b > 0 ? h - e : -h - o, a > 0 ? size - e : -o},
                     {h, b > 0 ? h + o : -h + e, a > 0 ? size + o : e});
            mesh.box(f, {b > 0 ? h - e : -h - o, -h, a > 0 ? size - e : -o},
                     {b > 0 ? h + o : -h + e, h, a > 0 ? size + o : e});
        }
}

void barrel(Mesh &mesh, const Frame &f, float height, int body, int band) {
    const float r = height * .33F;
    mesh.use(body), mesh.lathe(f,
                               {{0, 0},
                                {r * .9F, 0},
                                {r, height * .5F},
                                {r * .9F, height},
                                {r * .85F, height * .97F},
                                {0, height * .97F}},
                               18);
    mesh.use(band);
    for (const float z : {.18F, .5F, .82F})
        mesh.torus(f.moved({0, 0, height * z}), r * (z == .5F ? 1.F : .955F), height * .02F, 18, 6);
}

void cone(Mesh &mesh, const Frame &f, int orange, int white, float height) {
    mesh.use(orange), mesh.box(f, {height * .5F, height * .5F, height * .07F}),
        mesh.lathe(f, {{height * .3F, height * .05F}, {height * .2F, height * .42F}}, 12),
        mesh.lathe(f, {{height * .13F, height * .68F}, {height * .05F, height}, {0, height}}, 12);
    mesh.use(white),
        mesh.lathe(f, {{height * .2F, height * .42F}, {height * .13F, height * .68F}}, 12);
}

void hay_bale(Mesh &mesh, const Frame &f, int straw, V size) {
    mesh.use(straw), mesh.block(f, size, .02F);
}

void flag(Mesh &mesh, const Frame &f, int pole, int cloth, float height, P2 size) {
    mesh.use(pole), mesh.rod(f.o, f.at({0, 0, height}), .008F, 6),
        mesh.ball(f.moved({0, 0, height}), .014F, 8);
    mesh.use(cloth);
    constexpr int parts = 8;
    const auto wave = [&](float t) { return .035F * std::sin(t * 7.F) * t; };
    for (int i = 0; i < parts; ++i) {
        const float a = static_cast<float>(i) / parts, b = static_cast<float>(i + 1) / parts;
        const std::array<V, 4> c{f.at({a * size.x, wave(a), height - size.y - .01F}),
                                 f.at({b * size.x, wave(b), height - size.y - .01F}),
                                 f.at({b * size.x, wave(b), height - .01F}),
                                 f.at({a * size.x, wave(a), height - .01F})};
        const std::array<V, 4> x{V{a, 0, 0}, V{b, 0, 0}, V{b, 1, 0}, V{a, 1, 0}};
        mesh.flat(c, x);
    }
}

} // namespace studio

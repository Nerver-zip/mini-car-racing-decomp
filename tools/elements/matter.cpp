#include "matter.hpp"

#include "scene.hpp"

#include <algorithm>
#include <cmath>

namespace studio::elements {
namespace {

// Places as the viewer sees them: x to the right, y away. Wind blows along x.
P2 seen(V p) {
    const float k = std::sqrt(.5F);
    return {(p.x + p.y) * k, (p.y - p.x) * k};
}
float facing_away(const Hit &h, V n, float power) {
    return std::pow(1.F - clamp01(dot(h.view, n)), power);
}
// Strokes along `way`, `far` long: fine noise smeared in that direction, from 0 to 1.
float combed(P2 p, P2 way, float far, float fine, std::uint32_t seed) {
    constexpr int reach = 4;
    float sum = 0;
    for (int i = -reach; i <= reach; ++i) {
        const P2 q = p + way * (far * static_cast<float>(i) / (2 * reach));
        sum += noise(q.x * fine, q.y * fine, seed);
    }
    return clamp01(.5F + 2.1F * (sum / (2 * reach + 1) - .5F));
}

// Blown snow as on the courses of the original: white, grey-green and violet strokes that are
// equally strong at every size, drawn along `way`.
V blown(P2 p, P2 way, std::uint32_t seed) {
    constexpr std::array<float, 5> sizes{5.F, 11.F, 24.F, 50.F, 96.F},
        weights{.62F, .74F, .92F, 1.05F, 1.05F};
    float sum = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i)
        sum +=
            weights[i] *
            (combed(p, way, 3.1F / sizes[i], sizes[i], seed + static_cast<std::uint32_t>(i)) - .5F);
    const float tint = smooth(.42F, .66F, fbm(p.x * 6.5F, p.y * 6.5F, 5, seed + 9, .7F)),
                v = .57F + .62F * sum;
    const V white{.92F, .97F, .96F}, grey{.46F, .54F, .64F},
        dark = mix(V{.14F, .215F, .235F}, V{.115F, .125F, .25F}, tint);
    return v > .5F ? mix(grey, white, smooth(.5F, .95F, v)) : mix(dark, grey, smooth(.02F, .5F, v));
}

} // namespace

Paint snow(const Snow &k) {
    return [k](const Hit &h, Look &l) {
        const P2 q = seen(h.p), p = flat(h.p), fall = flat(h.n);
        const float broad = fbm(q.x * .42F, q.y * .5F, 4, k.seed);
        const float wind = fbm(q.x * 1.1F + 2.4F * broad, q.y * 5.2F + 1.8F * broad, 4, k.seed + 1);
        const float deep = smooth(.36F, .66F, .55F * broad + .45F * wind);
        V c = mix(k.hollow, k.lit, .25F + .75F * deep);
        // Strokes of white and of cold shade: few on level ground, dense on a slope.
        const float steep = smooth(.05F, .30F, length(fall)),
                    rough = clamp01(smooth(.44F, .60F, broad + .25F * (wind - .5F)) * .55F + steep);
        const P2 way = unit(fall * 7.F + P2{.25F, .75F});
        const float run = combed(p, way, .13F, 37.F, k.seed + 1),
                    fleck = combed(p, way, .08F, 58.F, k.seed + 4);
        const V shade{k.hollow.x * .42F, k.hollow.y * .56F, k.hollow.z * .60F};
        c = mix(c, k.lit * 1.06F, k.strokes * smooth(.56F, .72F, run) * (.25F + .60F * rough));
        c = mix(c, shade,
                k.strokes * smooth(.42F, .24F, .6F * run + .4F * fleck) * (.06F + .80F * rough));
        c *= .93F + .13F * noise(q.x * 34.F, q.y * 34.F, k.seed + 2);
        l.color = c, l.shine = 0, l.mirror = 0;
        bump(l, h.p, .022F, .055F * k.drift, [&](V a) {
            const P2 w = seen(a);
            return fbm(w.x * 1.1F + 2.4F * broad, w.y * 5.2F + 1.8F * broad, 4, k.seed + 1) +
                   .16F * noise(w.x * 15.F, w.y * 22.F, k.seed + 3);
        });
    };
}

Paint snowfield(Snowfield k) {
    const Paint open = snow({.lit = V{.80F, .85F, .88F} * k.light,
                             .hollow = V{.50F, .60F, .76F} * k.light,
                             .strokes = 1.F,
                             .seed = k.seed + 10});
    return [k = std::move(k), open](const Hit &h, Look &l) {
        open(h, l);
        const P2 p = flat(h.p), fall = flat(h.n);
        l.color = blown(p, unit(fall * 1.6F + P2{.64F, .77F}), k.seed + 40) * k.light;
        const float steep = studio::smooth(.10F, .42F, length(fall)),
                    broad = fbm(p.x * 1.1F, p.y * 1.1F, 4, k.seed + 20);
        const P2 way = unit(fall * 9.F + P2{.25F, .75F});
        // Packed snow, with folds that run down the banks.
        const float even = k.smooth(p) + .5F * (broad - .5F);
        if (even > .25F) {
            const float fold = combed(p, way, .42F, 13.F, k.seed + 21),
                        grain = fbm(p.x * 7.F, p.y * 10.F, 5, k.seed + 22, .85F);
            V packed = mix(V{.50F, .50F, .74F}, V{.77F, .77F, .90F},
                           clamp01(.62F + .5F * (broad - .5F) * (1 - steep) +
                                   1.1F * steep * (fold - .5F))) *
                       (k.light * (.50F + .62F * grain));
            // Where the wind reaches it, it lies in waves with a sharp white crest.
            const P2 q = seen(h.p);
            const float windy =
                k.waves * (1 - steep) *
                studio::smooth(.50F, .60F, fbm(q.x * .22F, q.y * .26F, 3, k.seed + 30));
            if (windy > 0) {
                const float bend = fbm(q.x * .7F, q.y * .9F, 4, k.seed + 31),
                            rise = fract(q.y * 1.9F + .55F * q.x + 3.4F * bend);
                const V wave = mix(V{.33F, .34F, .60F}, V{.80F, .80F, .93F},
                                   rise * rise * (.75F + .5F * fold)) *
                               k.light;
                packed = mix(packed, wave, .80F * windy);
            }
            l.color = mix(l.color, packed, studio::smooth(.25F, .60F, even));
        }
        // On some of the level land the wind laid old dirty snow bare.
        if (const float old =
                k.patches * (1 - steep) *
                studio::smooth(.54F, .60F, fbm(p.x * .20F, p.y * .20F, 3, k.seed + 32));
            old > 0) {
            const float spot = fbm(p.x * 1.7F + .6F * p.y, p.y * 3.6F - 1.2F * p.x, 4, k.seed + 33),
                        rough = combed(p, way, .09F, 30.F, k.seed + 34);
            const V flat_ = mix(V{.62F, .67F, .68F} * k.light, V{.20F, .20F, .17F} * k.light,
                                studio::smooth(.54F, .62F, spot + .22F * (rough - .5F)));
            l.color = mix(l.color, flat_ * (.90F + .2F * rough), .92F * old);
        }
        const float bare = k.rock(p);
        if (bare <= 0)
            return;
        const float patch = fbm(p.x * 2.3F, p.y * 2.3F, 4, k.seed + 23),
                    cover = studio::smooth(.50F, .60F, bare + .9F * (patch - .5F));
        if (cover <= 0)
            return;
        // Nearly black, with snow in every crack and on every ledge, drawn out along the fall.
        const P2 down = unit(way + P2{.3F, 0});
        const float run = combed(p, down, .12F, 36.F, k.seed + 24),
                    crag = fbm(h.p * 6.F, 5, k.seed + 25), fine = noise(h.p * 44.F, k.seed + 29),
                    white = studio::smooth(
                        .52F, .70F, .22F * run + .60F * crag + .24F * fine + .34F * (patch - .5F));
        const V stone = mix(V{.006F, .008F, .010F}, V{.055F, .075F, .074F}, run * fine);
        l.color = mix(l.color, mix(stone, V{.52F, .63F, .64F} * k.light, .88F * white), cover);
        bump(l, h.p, .020F, .06F * cover, [&](V a) {
            return fbm(a.x * 6.5F, a.y * 6.5F, 4, k.seed + 25, .62F) +
                   .4F * noise(a.x * 21.F, a.y * 21.F, k.seed + 28);
        });
    };
}

Paint rock_face(float light, std::uint32_t seed) {
    return [light, seed](const Hit &h, Look &l) {
        const float crag = fbm(h.p * 7.F, 5, seed), fine = noise(h.p * 45.F, seed + 1);
        l.color =
            mix(mix(V{.008F, .010F, .012F}, V{.06F, .08F, .08F}, fine * crag * 1.6F),
                V{.52F, .63F, .64F} * light, .8F * smooth(.56F, .70F, crag + .15F * (fine - .5F)));
        bump(l, h.p, .02F, .04F, [&](V a) { return fbm(a * 9.F, 3, seed + 2); });
    };
}

Paint rough_snow(float light, std::uint32_t seed) {
    return [light, seed](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float tuft = combed(p, P2{.35F, .94F}, .09F, 21.F, seed),
                    fine = noise(p.x * 46.F, p.y * 46.F, seed + 1),
                    broad = fbm(p.x * 1.7F, p.y * 1.7F, 3, seed + 2);
        const V grass = mix(V{.20F, .17F, .045F}, V{.36F, .31F, .12F}, fine);
        l.color = mix(V{.66F, .66F, .62F} * (.84F + .20F * fine), grass,
                      .88F * smooth(.56F, .68F, tuft + .30F * (broad - .5F))) *
                  light;
        l.shine = 0;
        bump(l, h.p, .012F, .028F, [&](V a) { return noise(a.x * 24.F, a.y * 24.F, seed + 3); });
    };
}

Paint capped(Paint below, const Snow &look, float from, float to) {
    const Paint white = snow(look);
    return [below = std::move(below), white, from, to, seed = look.seed](const Hit &h, Look &l) {
        const float patchy = (fbm(h.p * 5.F, 3, seed + 11) - .5F) * .36F;
        const float cover = smooth(from, to, h.n.z + patchy);
        if (cover < 1)
            below(h, l);
        if (cover <= 0)
            return;
        Look top;
        top.n = h.n;
        white(h, top);
        l.color = mix(l.color, top.color, cover), l.glow *= 1 - cover, l.mirror *= 1 - cover;
        l.shine *= 1 - cover, l.n = unit(mix(l.n, top.n, cover));
    };
}

Paint frozen(const Ice &k) {
    return [k](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = seen(h.p);
        const float cloud = fbm(p.x * .8F, p.y * .8F, 4, k.seed);
        // Short dashes, woven across the picture: white on blue on nearly black.
        const float one = combed(q, polar(.16F, 1), .12F, 44.F, k.seed + 1),
                    two = combed(q, polar(-.30F, 1), .10F, 52.F, k.seed + 2),
                    grain = noise(q.x * 30.F, q.y * 62.F, k.seed + 3);
        const float blue = smooth(.44F, .62F, one + .28F * (cloud - .5F)),
                    white = smooth(.66F, .80F, .55F * two + .30F * one + .24F * grain);
        l.color = mix(mix(k.deep, k.middle, blue), k.pale, white * (.45F + .8F * cloud));
        bump(l, h.p, .03F, .010F, [&](V a) { return fbm(a.x * 2.2F, a.y * 2.2F, 3, k.seed + 6); });
        l.mirror = (.05F + .36F * facing_away(h, l.n, 2.4F)) * (1 - .7F * white) * k.polish,
        l.rough = .06F, l.shine = .8F * (1 - .6F * white), l.shine_size = 75;
    };
}

Paint scorched(const Scorch &k) {
    return [k](const Hit &h, Look &l) {
        const P2 p = flat(h.p), fall = flat(h.n);
        const float steep = smooth(.05F, .30F, length(fall));
        // Down the slope where there is one, and every way where there is none.
        const P2 drift = polar(9.F * fbm(p.x * .45F, p.y * .45F, 2, k.seed), 1),
                 way = unit(fall * 7.F + drift * .6F);
        const float broad = fbm(p.x * 1.2F, p.y * 1.2F, 4, k.seed + 3),
                    run = combed(p, way, mix(.07F, .15F, steep), 47.F, k.seed + 1),
                    pale = combed(p, way, mix(.05F, .14F, steep), 56.F, k.seed + 2),
                    grain = noise(p.x * 58.F, p.y * 58.F, k.seed + 4);
        V c =
            mix(V{.003F, .003F, .0035F}, mix(V{.042F, .042F, .043F}, V{.030F, .044F, .064F}, steep),
                smooth(.42F, .80F, pale)) *
            (.62F + .76F * grain);
        // Level ground broke into plates. Thin cracks wander between them.
        const float bend = fbm(p.x * 2.1F, p.y * 2.1F, 3, k.seed + 5);
        const Cells plate = cells(p.x * 2.5F + 1.9F * bend, p.y * 2.5F - 1.9F * bend, k.seed + 6);
        const float crack = smooth(.060F, .018F, plate.edge()) *
                            smooth(.56F - .12F * k.heat, .66F - .12F * k.heat, bend) *
                            (1 - .7F * steep);
        const float from = mix(.925F, .80F, steep) - .12F * k.heat - .34F * (broad - .5F),
                    hot = clamp01(smooth(from, from + .11F, run) + crack);
        // Mostly orange red, with a little yellow in the middle of the widest strokes.
        const float tone = clamp01(.75F * noise(p.x * 13.F, p.y * 13.F, k.seed + 7) +
                                   .7F * smooth(from + .08F, from + .25F, run));
        const V fire = tone < .6F
                           ? mix(V{.10F, .010F, .002F}, V{.36F, .058F, .005F}, tone / .6F)
                           : mix(V{.36F, .058F, .005F}, V{.52F, .20F, .020F}, (tone - .6F) / .4F);
        l.color = mix(c, fire, hot), l.glow = fire * (1.6F * k.glow * hot), l.shine = .06F;
        bump(l, h.p, .018F, .030F, [&](V a) {
            const P2 b = flat(a);
            return fbm(b.x * 6.F, b.y * 6.F, 3, k.seed + 8) +
                   .5F * noise(b.x * 26.F, b.y * 26.F, k.seed + 9);
        });
    };
}

Paint embers(float glow, std::uint32_t seed) {
    return [glow, seed](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const Cells grit = cells(p.x * 40.F, p.y * 40.F, seed + 7),
                    coal = cells(p.x * 24.F, p.y * 24.F, seed + 8);
        // Crushed rock in blue black and grey, with glowing crumbs in it.
        const float pick = hash(grit.id, 5, 6, seed);
        l.color = mix(V{.022F, .030F, .040F}, V{.17F, .19F, .21F}, pick * pick) *
                  (.45F + .55F * smooth(.0F, .20F, grit.edge()));
        const float heat = fbm(p.x * 2.1F, p.y * 2.1F, 3, seed + 9),
                    age = hash(coal.id, 9, 1, seed);
        const float live = smooth(.83F, .87F, hash(coal.id, 7, 8, seed) + .30F * (heat - .45F)) *
                           smooth(.46F, .30F, coal.near);
        const V fire = mix(V{.42F, .035F, .004F}, V{.95F, .24F, .016F}, age);
        l.color = mix(l.color, fire, live), l.glow = fire * (.75F * live * glow);
        bump(l, h.p, .010F, .020F, [&](V a) { return noise(a.x * 40.F, a.y * 40.F, seed + 4); });
    };
}

Paint lava(float heat, std::uint32_t seed) {
    return [heat, seed](const Hit &h, Look &l) {
        const P2 q = flat(h.p);
        // Blots within blots: yellow where it boils up, dark red where a skin forms.
        const float bend = fbm(q.x * 1.7F, q.y * 1.7F, 3, seed),
                    blot =
                        fbm(q.x * 4.4F + 2.2F * bend, q.y * 4.4F - 2.2F * bend, 5, seed + 1, .66F),
                    fine = fbm(q.x * 15.F, q.y * 15.F, 3, seed + 2, .6F);
        const float ridge = 1 - std::abs(2 * fbm(q.x * 4.1F - bend, q.y * 4.1F, 4, seed + 3) - 1);
        const float hot = clamp01(.06F + .42F * heat + 2.5F * (blot - .5F) + .9F * (fine - .5F) +
                                  .8F * (ridge - .78F));
        const V skin{.22F, .012F, .0F}, red{.74F, .065F, .002F}, orange{1.0F, .165F, .006F},
            yellow{1.25F, .56F, .05F};
        const V fire = hot < .30F   ? mix(skin, red, hot / .30F)
                       : hot < .62F ? mix(red, orange, (hot - .30F) / .32F)
                                    : mix(orange, yellow, (hot - .62F) / .38F);
        l.color = fire * .25F, l.glow = fire * .80F, l.shine = .10F;
    };
}

} // namespace studio::elements

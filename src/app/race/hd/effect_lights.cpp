#include "effect_lights.hpp"

#include "mcr/simulation/fun_projectile_impact_effects.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace mcr::app::race {
namespace {

using Color = std::array<float, 3>;
using Point = std::array<float, 3>;

// Colours come from the sprites in DAT 357 and from the beam palettes, in linear light.
struct Glow {
    Color color{};
    float intensity{};
    float range{};
};

// Every light of a car has 70 or more, so an effect only takes places that cars leave.
// A destroyed car has no lamps, and its fire takes one of their places.
constexpr int fire_priority = 120;
constexpr int hit_priority = 60;
constexpr int mine_priority = 55;
constexpr int shot_priority = 50;
constexpr int nitro_priority = 45;
constexpr int bullet_priority = 20; // the machinegun and what it hits

// Shots and hits closer than this are one light.
constexpr float salvo_reach = 0.35F;

constexpr Color exhaust{1.0F, 0.50F, 0.16F};
constexpr Color electric{0.35F, 0.34F, 1.0F};

// A place a little above the road, or the light would only graze it.
constexpr float shot_lift = 0.05F, hit_lift = 0.10F, mine_lift = 0.06F, fire_lift = 0.14F;

// The fireball has 25 frames of 4 ticks and starts one tick early.
constexpr int last_fire_age = 99;

std::optional<Glow> shot_glow(int weapon) noexcept {
    switch (weapon) {
    case 0: return Glow{{1.0F, 0.85F, 0.22F}, 0.25F, 0.6F};
    case 1:
    case 3: return Glow{exhaust, 1.0F, 1.4F};
    case 5: return Glow{exhaust, 0.25F, 1.4F}; // six fly together
    case 6: return Glow{electric, 1.0F, 1.4F};
    case 2: return Glow{{0.36F, 0.30F, 1.0F}, 1.0F, 1.4F};
    case 4: return Glow{{0.15F, 1.0F, 0.25F}, 0.45F, 1.3F}; // one beam of a pair
    case 8: return Glow{{0.36F, 0.05F, 1.0F}, 0.45F, 1.3F};
    case 7: return Glow{{1.0F, 0.05F, 0.07F}, 1.8F, 2.0F};
    default: return std::nullopt; // 9, a cluster fragment, has no glow
    }
}

bool has_exhaust(int weapon) noexcept {
    return weapon == 1 || weapon == 3 || weapon == 5 || weapon == 6;
}

std::optional<Glow> mine_glow(int rear_weapon) noexcept {
    switch (rear_weapon) {
    case 0: return Glow{{1.0F, 0.05F, 0.04F}, 0.9F, 0.7F};
    case 3: return Glow{{0.18F, 0.16F, 1.0F}, 0.9F, 0.7F};
    default: return std::nullopt; // oil, glue and the cluster mine have no lamp
    }
}

// How much of the lamp each frame of a mine shows. The two sprites blink alike.
constexpr std::array<float, 10> mine_blink{0.16F, 0.18F, 0.33F, 0.77F, 1.0F,
                                           0.77F, 0.33F, 0.18F, 0.16F, 0.16F};

std::optional<Glow> hit_glow(int slot, int frame) noexcept {
    switch (slot) {
    case 11: return Glow{{1.0F, 0.58F, 0.13F}, 0.3F, 0.6F};
    case 12: return Glow{{1.0F, 0.25F, 0.03F}, 1.2F, 1.3F};
    case 13: return Glow{{1.0F, 0.54F, 0.07F}, 3.0F, 2.6F};
    case 15: return Glow{electric, 1.6F, 1.6F};
    case 16: return Glow{{0.12F, 1.0F, 0.33F}, 1.3F, 1.4F};
    case 18: return Glow{electric, 0.9F, 1.2F};
    case 19: return Glow{{1.0F, 0.11F, 1.0F}, 1.3F, 1.4F};
    case 20: { // a blue ball that breaks up into red sparks
        const float red = std::clamp((static_cast<float>(frame) - 8.0F) / 8.0F, 0.0F, 1.0F);
        return Glow{{std::lerp(0.22F, 1.0F, red), std::lerp(0.06F, 0.05F, red),
                     std::lerp(1.0F, 0.05F, red)},
                    3.4F,
                    3.0F};
    }
    default: return std::nullopt; // 14 and 24 burn on a destroyed car, which has its own light
    }
}

// How much of its light a hit has left. The sparks on a car under EMP repeat until it
// ends. Their area flickers six times a second, which a light must not do.
float hit_strength(int slot, int frame) noexcept {
    const auto play = simulation::find_fun_impact_slot(static_cast<std::uint8_t>(slot));
    if (!play || play->frames < 2) return 0.0F;
    const float part = static_cast<float>(frame) / static_cast<float>(play->frames - 1);
    if (play->loops) return 1.0F + 0.06F * std::sin(part * 2.0F * std::numbers::pi_v<float>);
    return std::pow(std::clamp(1.0F - part, 0.0F, 1.0F), 1.5F);
}

float distance(const Point &a, const Point &b) noexcept {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

EffectLight light_of(EffectKind kind, int id, const Point &at, const Glow &glow, int layer,
                     int priority) {
    hd::DynamicLightInput light;
    light.position = at;
    light.color = glow.color;
    light.intensity = glow.intensity;
    light.range = glow.range;
    light.layer = layer == 0 ? 0 : 1;
    light.priority = priority;
    light.steady_rank = kind != EffectKind::fire;
    light.road_only = true; // or it shines through a road on pillars
    return {light, kind, id};
}

// The flash, and then the weaker light of the fireball until its last frame.
EffectLight fire_light(const CarFire &fire) {
    const float age = static_cast<float>(fire.age);
    const float flash = std::max(0.0F, 1.0F - age / 44.0F);
    const float burnt = age / static_cast<float>(last_fire_age);
    return light_of(EffectKind::fire, 0,
                    {static_cast<float>(fire.at[0]), static_cast<float>(fire.at[1]),
                     static_cast<float>(fire.at[2]) + fire_lift},
                    {{1.0F, std::lerp(0.50F, 0.22F, burnt), std::lerp(0.12F, 0.02F, burnt)},
                     4.6F * flash * flash + 0.9F * (1.0F - burnt),
                     4.2F},
                    fire.layer, fire_priority);
}

// Walls stop the light of an explosion. A pixel pays for each of these tests, so only the
// two nearest to the middle of the view have it. Hits have none: one on a wall is inside of
// it, and the test would turn it off.
void add_fires(const EffectScene &scene, const hd::CullView &view, std::vector<EffectLight> &out) {
    struct Seen {
        EffectLight fire;
        double off_middle;
    };
    std::vector<Seen> seen;
    for (const auto &fire : scene.fires) {
        if (fire.age < 0 || fire.age >= last_fire_age) continue;
        const auto made = fire_light(fire);
        if (const auto off = hd::light_in_view(view, made.light.position, made.light.range))
            seen.push_back({made, *off});
    }
    std::stable_sort(seen.begin(), seen.end(),
                     [](const Seen &a, const Seen &b) { return a.off_middle < b.off_middle; });
    for (std::size_t i = 0; i < seen.size(); ++i) {
        if (i < 2U) {
            seen[i].fire.light.shadow_height = fire_lift;
            seen[i].fire.light.road_only = false; // the test covers it, and banks further away
        }
        out.push_back(seen[i].fire);
    }
}

void add_mines(const EffectScene &scene, std::vector<EffectLight> &out) {
    for (const auto &mine : scene.mines) {
        auto glow = mine_glow(mine.definition);
        if (!glow) continue;
        glow->intensity *= mine_blink[mine.animation_frame % mine_blink.size()];
        out.push_back(light_of(EffectKind::mine, mine.definition,
                               {mine.x, mine.y, mine.z + mine_lift}, *glow, mine.layer,
                               mine_priority));
    }
}

// A light for every shot would let one salvo use up all places.
void add_shots(const EffectScene &scene, std::vector<EffectLight> &out) {
    struct Salvo {
        const simulation::FunFrontProjectileWorld::Shot *first;
        Point start, sum;
        Glow glow;
        int shots;
    };
    std::vector<Salvo> salvos;
    for (const auto &shot : scene.shots) {
        const auto glow = shot_glow(shot.weapon_id);
        if (!glow) continue;
        const auto &p = shot.motion.position;
        const auto &d = shot.motion.direction;
        Point at{p.x, p.y, p.z + shot_lift};
        const float length = std::hypot(d.x, d.y, d.z);
        if (has_exhaust(shot.weapon_id) && length > 1e-6F) {
            constexpr float behind = 0.07F; // the length of half a missile
            at[0] -= d.x / length * behind;
            at[1] -= d.y / length * behind;
            at[2] -= d.z / length * behind;
        }
        const auto found = std::find_if(salvos.begin(), salvos.end(), [&](const Salvo &salvo) {
            return salvo.first->owner == shot.owner && salvo.first->weapon_id == shot.weapon_id &&
                   salvo.first->layer == shot.layer && distance(salvo.start, at) < salvo_reach;
        });
        if (found == salvos.end()) {
            salvos.push_back({&shot, at, at, *glow, 1});
            continue;
        }
        for (std::size_t i = 0; i < at.size(); ++i) found->sum[i] += at[i];
        found->glow.intensity += glow->intensity;
        ++found->shots;
    }
    for (auto &salvo : salvos) {
        for (auto &axis : salvo.sum) axis /= static_cast<float>(salvo.shots);
        out.push_back(light_of(EffectKind::shot, salvo.first->weapon_id, salvo.sum, salvo.glow,
                               salvo.first->layer,
                               salvo.first->weapon_id == 0 ? bullet_priority : shot_priority));
    }
}

// Several hits in one place are one explosion to the eye: a mine makes two sprites for one
// contact, and a salvo lands together. The brightest one gives the light.
void add_hit(int slot, int frame, int layer, const Point &at, std::vector<EffectLight> &out) {
    auto glow = hit_glow(slot, frame);
    if (!glow) return;
    glow->intensity *= hit_strength(slot, frame);
    const auto light = light_of(EffectKind::hit, slot, {at[0], at[1], at[2] + hit_lift}, *glow,
                                layer, slot == 11 ? bullet_priority : hit_priority);
    // Two cars side by side can both be under EMP. Only sparks of one car are one light.
    const float reach = slot == 18 ? 0.10F : salvo_reach;
    const auto same = std::find_if(out.begin(), out.end(), [&](const EffectLight &other) {
        return other.kind == EffectKind::hit && other.id == slot &&
               other.light.layer == light.light.layer &&
               distance(other.light.position, light.light.position) < reach;
    });
    if (same == out.end()) out.push_back(light);
    else if (same->light.intensity < light.light.intensity) *same = light;
}

void add_hits(const EffectScene &scene, std::vector<EffectLight> &out) {
    for (const auto &hit : scene.hits)
        add_hit(hit.effect_id, hit.frame, hit.layer, hit.position, out);
    for (const auto &hit : scene.laser_hits) add_hit(16, hit.frame, hit.layer, hit.position, out);
}

// One glow for each car. Its flames come together, from the first sample of nozzle 0 on.
void add_nitro(const EffectScene &scene, std::vector<EffectLight> &out) {
    for (std::size_t i = 0; i < scene.flames.size();) {
        Point sum{};
        std::size_t end = i;
        do {
            for (std::size_t axis = 0; axis < sum.size(); ++axis)
                sum[axis] += scene.flames[end].position[axis];
            ++end;
        } while (end < scene.flames.size() &&
                 (scene.flames[end].nozzle != 0U || scene.flames[end].sample != 0U));
        for (auto &axis : sum) axis /= static_cast<float>(end - i);
        sum[2] += 0.04F;
        out.push_back(light_of(EffectKind::nitro, 0, sum, {{1.0F, 0.56F, 0.18F}, 2.1F, 1.65F},
                               scene.flames[i].layer, nitro_priority));
        i = end;
    }
}

std::size_t most_lights(hd::LightingQuality quality) noexcept {
    switch (quality) {
    case hd::LightingQuality::high: return 12U;
    case hd::LightingQuality::medium: return 8U;
    case hd::LightingQuality::low: break;
    }
    return 4U;
}

} // namespace

std::vector<EffectLight> effect_lights(const EffectScene &scene, const hd::CullView &view) {
    std::vector<EffectLight> lights;
    add_fires(scene, view, lights);

    std::vector<EffectLight> glows;
    add_hits(scene, glows);
    add_mines(scene, glows);
    add_shots(scene, glows);
    add_nitro(scene, glows);

    struct Ranked {
        const EffectLight *glow;
        double off_middle;
    };
    std::vector<Ranked> seen;
    for (const auto &glow : glows) {
        if (glow.light.intensity <= 1e-4F) continue;
        if (const auto off = hd::light_in_view(view, glow.light.position, glow.light.range))
            seen.push_back({&glow, *off});
    }
    // By place and not by brightness: blinking mines would take turns otherwise.
    std::stable_sort(seen.begin(), seen.end(), [](const Ranked &a, const Ranked &b) {
        if (a.glow->light.priority != b.glow->light.priority)
            return a.glow->light.priority > b.glow->light.priority;
        return a.off_middle < b.off_middle;
    });
    const auto most = most_lights(view.quality);
    std::size_t taken = 0, mines = 0;
    for (const auto &[glow, off] : seen) {
        if (taken == most) break;
        // A minefield must leave light for the shots around it.
        if (glow->kind == EffectKind::mine && ++mines > most / 2U) continue;
        lights.push_back(*glow);
        ++taken;
    }
    return lights;
}

} // namespace mcr::app::race

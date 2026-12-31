// The lights of a fight on a night course. They are plain data, so this needs no
// OpenGL context.
#include "race/hd/effect_lights.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace mcr::app::race;
namespace hd = mcr::hd;
namespace simulation = mcr::simulation;

int failures = 0;
void check(bool ok, const std::string &what) {
    if (ok) return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

bool near(double a, double b, double by = 1e-4) { return std::abs(a - b) <= by; }

// A view of 1280x720 pixels with the origin of the world in its middle.
hd::CullView view_at(hd::LightingQuality quality = hd::LightingQuality::high) {
    hd::CullView view{-640.0, -360.0, 1280.0, 720.0};
    view.camera_matrix = {199.12127F, 199.12127F, 0.0F, 0.0F, -68.10348F, 68.10348F,
                          264.61744F, 0.0F,       0.0F, 0.0F, 1.0F,       0.0F,
                          0.0F,       0.0F,       0.0F, 1.0F};
    view.quality = quality;
    return view;
}

using Shot = simulation::FunFrontProjectileWorld::Shot;
using Mine = simulation::FunRearMineWorld::Mine;
using Hit = simulation::FunEmpImpactVisual;
using Color = std::array<float, 3>;

Shot shot(int weapon, float x, float y, int owner = 0, int layer = 0) {
    Shot made{};
    made.motion.position = {x, y, 0.1F};
    made.motion.direction = {1.0F, 0.0F, 0.0F};
    made.weapon_id = weapon;
    made.owner = static_cast<std::uint8_t>(owner);
    made.layer = static_cast<std::int8_t>(layer);
    return made;
}

Mine mine(int definition, float x, float y, int frame = 4, int layer = 0) {
    Mine made{};
    made.x = x, made.y = y;
    made.definition = definition;
    made.animation_frame = static_cast<std::uint8_t>(frame);
    made.layer = static_cast<std::uint8_t>(layer);
    return made;
}

Hit hit(int slot, int frame, float x = 0.0F, float y = 0.0F, int layer = 0) {
    return {{x, y, 0.1F},
            static_cast<std::uint8_t>(slot),
            static_cast<std::uint8_t>(frame),
            static_cast<std::uint8_t>(layer)};
}

std::vector<EffectLight> of_shots(std::vector<Shot> shots, const hd::CullView &view = view_at()) {
    return effect_lights({.shots = shots}, view);
}
std::vector<EffectLight> of_mines(std::vector<Mine> mines, const hd::CullView &view = view_at()) {
    return effect_lights({.mines = mines}, view);
}
std::vector<EffectLight> of_hits(std::vector<Hit> hits, const hd::CullView &view = view_at()) {
    return effect_lights({.hits = hits}, view);
}

bool gives(const std::vector<EffectLight> &lights, const Color &color, float intensity, float range,
           int priority) {
    if (lights.size() != 1U) return false;
    const auto &light = lights[0].light;
    return near(light.color[0], color[0]) && near(light.color[1], color[1]) &&
           near(light.color[2], color[2]) && near(light.intensity, intensity) &&
           near(light.range, range) && light.priority == priority &&
           light.kind == hd::LightKind::point && light.affects_ground && light.affects_vehicles;
}

void every_mine_has_its_lamp() {
    check(gives(of_mines({mine(0, 0, 0)}), {1.0F, 0.05F, 0.04F}, 0.9F, 0.7F, 55),
          "a mine glows red");
    check(gives(of_mines({mine(3, 0, 0)}), {0.18F, 0.16F, 1.0F}, 0.9F, 0.7F, 55),
          "an EMP mine glows blue");
    for (const int dark : {1, 2, 4, 5, -1})
        check(of_mines({mine(dark, 0, 0)}).empty(),
              "rear weapon " + std::to_string(dark) + " has no lamp");
}

void mines_blink_like_their_sprite() {
    constexpr std::array art{0.16, 0.18, 0.33, 0.77, 1.0, 0.77, 0.33, 0.18, 0.16, 0.16};
    for (const int kind : {0, 3})
        for (int frame = 0; frame < 10; ++frame) {
            const auto lights = of_mines({mine(kind, 0, 0, frame)});
            check(lights.size() == 1U &&
                      near(lights[0].light.intensity, 0.9 * art[static_cast<std::size_t>(frame)]),
                  "mine " + std::to_string(kind) + " frame " + std::to_string(frame));
        }
}

void every_shot_has_its_light() {
    struct Row {
        int weapon;
        Color color;
        float intensity, range;
        int priority;
    };
    constexpr Color warm{1.0F, 0.50F, 0.16F}, electric{0.35F, 0.34F, 1.0F};
    // One Laser or Disruptor beam has half of what the table gives for a pair, and a
    // swarmer a quarter of a missile.
    for (const auto &row :
         {Row{0, {1.0F, 0.85F, 0.22F}, 0.25F, 0.6F, 20}, Row{1, warm, 1.0F, 1.4F, 50},
          Row{3, warm, 1.0F, 1.4F, 50}, Row{5, warm, 0.25F, 1.4F, 50},
          Row{6, electric, 1.0F, 1.4F, 50}, Row{2, {0.36F, 0.30F, 1.0F}, 1.0F, 1.4F, 50},
          Row{4, {0.15F, 1.0F, 0.25F}, 0.45F, 1.3F, 50},
          Row{8, {0.36F, 0.05F, 1.0F}, 0.45F, 1.3F, 50},
          Row{7, {1.0F, 0.05F, 0.07F}, 1.8F, 2.0F, 50}})
        check(gives(of_shots({shot(row.weapon, 0, 0)}), row.color, row.intensity, row.range,
                    row.priority),
              "light of weapon " + std::to_string(row.weapon));
    for (const int dark : {9, 10, 99, -1})
        check(of_shots({shot(dark, 0, 0)}).empty(),
              "weapon " + std::to_string(dark) + " has no light");
    // The exhaust burns behind the missile, and a ball glows where it is.
    for (const int missile : {1, 3, 5, 6})
        check(of_shots({shot(missile, 0, 0)})[0].light.position[0] < -0.03F,
              "the exhaust of weapon " + std::to_string(missile) + " is behind it");
    for (const int ball : {0, 2, 4, 7, 8})
        check(near(of_shots({shot(ball, 0, 0)})[0].light.position[0], 0.0),
              "weapon " + std::to_string(ball) + " glows where it is");
}

void every_hit_has_its_light() {
    struct Row {
        int slot;
        Color color;
        float intensity, range;
        int priority, frames;
    };
    constexpr Color electric{0.35F, 0.34F, 1.0F};
    for (const auto &row :
         {Row{11, {1.0F, 0.58F, 0.13F}, 0.3F, 0.6F, 20, 10},
          Row{12, {1.0F, 0.25F, 0.03F}, 1.2F, 1.3F, 60, 23},
          Row{13, {1.0F, 0.54F, 0.07F}, 3.0F, 2.6F, 60, 19}, Row{15, electric, 1.6F, 1.6F, 60, 9},
          Row{16, {0.12F, 1.0F, 0.33F}, 1.3F, 1.4F, 60, 9},
          Row{19, {1.0F, 0.11F, 1.0F}, 1.3F, 1.4F, 60, 9},
          Row{20, {0.22F, 0.06F, 1.0F}, 3.4F, 3.0F, 60, 29}}) {
        const auto name = "hit " + std::to_string(row.slot);
        check(gives(of_hits({hit(row.slot, 0)}), row.color, row.intensity, row.range, row.priority),
              name + " starts with its full light");
        float before = row.intensity + 1.0F;
        for (int frame = 0; frame < row.frames - 1; ++frame) {
            const auto lights = of_hits({hit(row.slot, frame)});
            check(lights.size() == 1U && lights[0].light.intensity < before,
                  name + " fades at frame " + std::to_string(frame));
            if (!lights.empty()) before = lights[0].light.intensity;
        }
        check(of_hits({hit(row.slot, row.frames - 1)}).empty(),
              name + " is dark when its animation ends");
    }
    const std::array laser{simulation::FunLaserImpactVisual{{0.0F, 0.0F, 0.1F}, 0U, 0U}};
    check(gives(effect_lights({.laser_hits = laser}, view_at()), {0.12F, 1.0F, 0.33F}, 1.3F, 1.4F,
                60),
          "the hit of an own Laser has the light of slot 16");
    for (const int dark : {0, 10, 14, 17, 21, 24, 60, 255})
        check(of_hits({hit(dark, 0)}).empty(), "slot " + std::to_string(dark) + " has no light");

    // The torpedo starts as a blue ball and breaks up into red sparks.
    const auto early = of_hits({hit(20, 4)})[0].light.color;
    const auto late = of_hits({hit(20, 20)})[0].light.color;
    const auto middle = of_hits({hit(20, 12)})[0].light.color;
    check(early[2] > 0.9F && early[0] < 0.3F && late[0] > 0.9F && late[2] < 0.1F &&
              middle[0] > 0.4F && middle[2] > 0.4F,
          "the hit of a Quantumtorpedo turns from blue to red around frame 12");
}

void emp_on_a_car_does_not_strobe() {
    float least = 10.0F, most = 0.0F;
    for (int frame = 0; frame < 30; ++frame) {
        const auto lights = of_hits({hit(18, frame)});
        check(gives(lights, {0.35F, 0.34F, 1.0F}, lights.empty() ? 0.0F : lights[0].light.intensity,
                    1.2F, 60),
              "a car under EMP glows at frame " + std::to_string(frame));
        if (lights.empty()) continue;
        least = std::min(least, lights[0].light.intensity);
        most = std::max(most, lights[0].light.intensity);
    }
    check(least > 0.9F * 0.925F && most < 0.9F * 1.075F && most / least <= 1.15F,
          "the glow varies by at most 15%, got " + std::to_string(least) + " to " +
              std::to_string(most));
}

void a_destroyed_car_burns() {
    const auto at = [](int age) {
        const std::array fires{CarFire{{1.0, 0.5, 0.2}, age, 0}};
        return effect_lights({.fires = fires}, view_at());
    };
    const auto first = at(0);
    check(gives(first, {1.0F, 0.50F, 0.12F}, 5.5F, 4.2F, 120) &&
              near(first[0].light.position[2], 0.34),
          "an explosion starts as a strong flash over the car");
    float before = 6.0F;
    for (int age = 0; age < 99; ++age) {
        const auto lights = at(age);
        const double flash = std::max(0.0, 1.0 - age / 44.0);
        check(lights.size() == 1U && lights[0].light.intensity < before &&
                  near(lights[0].light.intensity, 4.6 * flash * flash + 0.9 * (1.0 - age / 99.0)),
              "the fire fades at age " + std::to_string(age));
        if (!lights.empty()) before = lights[0].light.intensity;
    }
    const auto embers = at(98)[0].light.color;
    check(near(embers[0], 1.0) && near(embers[1], 0.22, 0.01) && near(embers[2], 0.02, 0.01),
          "the fire turns red");
    check(at(99).empty() && at(120).empty(), "the light ends with the fireball");
    check(at(-1).empty(), "a car that drives does not burn");
}

void two_explosions_have_shadows() {
    std::vector<CarFire> fires;
    for (const double x : {1.2, 0.1, -0.6, 0.9}) fires.push_back({{x, 0.0, 0.0}, 10, 0});
    for (const auto quality :
         {hd::LightingQuality::low, hd::LightingQuality::medium, hd::LightingQuality::high}) {
        const auto lights = effect_lights({.fires = fires}, view_at(quality));
        check(lights.size() == 4U, "every explosion in the view gives light");
        int with = 0;
        for (const auto &light : lights) {
            const bool near_middle = std::abs(light.light.position[0]) < 0.7F;
            check((light.light.shadow_height > 0.0F) == near_middle,
                  "the explosions nearest to the middle have shadows");
            with += light.light.shadow_height > 0.0F;
        }
        check(with == 2, "two explosions have shadows at every quality");
    }
    const auto others = effect_lights({.shots = std::array{shot(7, 0, 0)},
                                       .mines = std::array{mine(0, 1, 0)},
                                       .hits = std::array{hit(20, 0, -1.0F)}},
                                      view_at());
    check(others.size() == 3U &&
              std::none_of(others.begin(), others.end(),
                           [](const auto &light) { return light.light.shadow_height > 0.0F; }),
          "shots, hits and mines have no shadow test");
}

// A road on pillars is no bridge to the layers, and lights went through it to what is below.
void lights_stay_on_their_road() {
    std::vector<CarFire> fires;
    for (const double x : {0.0, 0.3, 0.6}) fires.push_back({{x, 0.0, 0.0}, 10, 0});
    const std::array flames{simulation::FunNitroFlameRecord{{0, 1, 0}, 0U, 0U, 0U, 0U}};
    const auto lights = effect_lights({.fires = fires,
                                       .shots = std::array{shot(7, 0, 0), shot(4, 0, 0)},
                                       .mines = std::array{mine(0, 1, 0)},
                                       .hits = std::array{hit(13, 0), hit(18, 0)},
                                       .flames = flames},
                                      view_at());
    check(lights.size() == 9U, "every effect gives light");
    for (const auto &light : lights)
        check(light.light.road_only == (light.light.shadow_height == 0.0F),
              "a light without a shadow test must leave out what lies below its road");
}

void lights_keep_the_layer_of_their_effect() {
    for (const int layer : {0, 1, 3}) {
        const int want = layer == 0 ? 0 : 1;
        const std::array fires{CarFire{{0, 0, 0}, 0, layer}};
        const std::array flames{simulation::FunNitroFlameRecord{
            {0, 0, 0}, 0U, static_cast<std::uint8_t>(layer), 0U, 0U}};
        for (const auto &lights :
             {of_shots({shot(3, 0, 0, 0, layer)}), of_mines({mine(0, 0, 0, 4, layer)}),
              of_hits({hit(13, 0, 0, 0, layer)}), effect_lights({.fires = fires}, view_at()),
              effect_lights({.flames = flames}, view_at())})
            check(lights.size() == 1U && lights[0].light.layer == want,
                  "layer " + std::to_string(layer));
    }
}

void a_salvo_is_one_light() {
    std::vector<Shot> six;
    for (int i = 0; i < 6; ++i) six.push_back(shot(5, 0.02F * static_cast<float>(i), 0.0F));
    const auto salvo = of_shots(six);
    check(salvo.size() == 1U && near(salvo[0].light.intensity, 1.5) &&
              near(salvo[0].light.position[0], 0.05 - 0.07),
          "six swarmers shine once, from their middle, half again as bright as a missile");
    const auto pair = of_shots({shot(4, 0, 0.05F), shot(4, 0, -0.05F)});
    check(pair.size() == 1U && near(pair[0].light.intensity, 0.9) &&
              near(pair[0].light.position[1], 0.0),
          "a pair of Laser beams has the light of the table");
    check(near(of_shots({shot(8, 0, 0.05F), shot(8, 0, -0.05F)})[0].light.intensity, 0.9),
          "a pair of Disruptor beams has the light of the table");
    check(of_shots({shot(3, 0, 0), shot(3, 0.34F, 0)}).size() == 1U &&
              of_shots({shot(3, 0, 0), shot(3, 0.36F, 0)}).size() == 2U,
          "shots merge within 0.35 units");
    check(of_shots({shot(3, 0, 0, 0), shot(3, 0.1F, 0, 1)}).size() == 2U &&
              of_shots({shot(3, 0, 0), shot(1, 0.1F, 0)}).size() == 2U &&
              of_shots({shot(3, 0, 0, 0, 0), shot(3, 0.1F, 0, 0, 1)}).size() == 2U,
          "another owner, weapon or layer keeps its own light");
    const auto twice = of_hits({hit(13, 6, 0, 0), hit(13, 0, 0.2F, 0)});
    check(twice.size() == 1U && near(twice[0].light.intensity, 3.0),
          "two sprites of one explosion give the light of the brighter one");
    check(of_hits({hit(13, 0, 0, 0), hit(13, 0, 0.5F, 0)}).size() == 2U,
          "explosions apart have their own lights");
    check(of_hits({hit(18, 0, 0, 0), hit(18, 0, 0.2F, 0)}).size() == 2U,
          "two cars side by side both glow under EMP");
}

void each_boosting_car_has_one_glow() {
    std::vector<simulation::FunNitroFlameRecord> flames;
    const auto boost = [&](float x) {
        for (int nozzle = 0; nozzle < 2; ++nozzle)
            for (int sample = 0; sample < 10; ++sample)
                flames.push_back(
                    {{x - 0.01F * static_cast<float>(sample), nozzle == 0 ? 0.03F : -0.03F, 0.1F},
                     0U,
                     0U,
                     static_cast<std::uint8_t>(nozzle),
                     static_cast<std::uint8_t>(sample)});
    };
    boost(0.0F);
    auto lights = effect_lights({.flames = flames}, view_at());
    // Two lights of 1.05 at one nozzle made this until now.
    check(gives(lights, {1.0F, 0.56F, 0.18F}, 2.1F, 1.65F, 45) &&
              near(lights[0].light.position[1], 0.0),
          "one car keeps its brightness, from the middle of its nozzles");
    boost(1.0F), boost(-1.0F);
    lights = effect_lights({.flames = flames}, view_at());
    check(lights.size() == 3U, "every boosting car glows");
}

std::size_t count(const std::vector<EffectLight> &lights, EffectKind kind) {
    return static_cast<std::size_t>(std::count_if(
        lights.begin(), lights.end(), [&](const auto &light) { return light.kind == kind; }));
}

void the_view_has_room_for_so_many() {
    std::vector<Shot> shots;
    std::vector<Mine> mines;
    std::vector<Hit> hits;
    std::vector<CarFire> fires;
    // Places along a line across the view, more than 0.35 units apart.
    const auto along = [](int i) { return 0.4F * static_cast<float>(i - 10) / 2.0F; };
    for (int i = 0; i < 20; ++i) {
        shots.push_back(shot(3, along(i), 0.0F, i));
        mines.push_back(mine(0, along(i), 0.3F));
        fires.push_back({{along(i), 0, 0}, 0, 0});
    }
    hits.push_back(hit(13, 0)), hits.push_back(hit(11, 0, 1.0F, 0));
    for (const auto &[quality, most] :
         {std::pair{hd::LightingQuality::high, 12U}, std::pair{hd::LightingQuality::medium, 8U},
          std::pair{hd::LightingQuality::low, 4U}}) {
        const auto name = " at quality " + std::to_string(static_cast<int>(quality));
        const auto view = view_at(quality);
        const auto all =
            effect_lights({.fires = fires, .shots = shots, .mines = mines, .hits = hits}, view);
        check(count(all, EffectKind::fire) == 20U, "car explosions are not counted" + name);
        check(all.size() - 20U == most, "there are at most " + std::to_string(most) + name);
        check(count(all, EffectKind::mine) == most / 2U, "mines take at most half" + name);
        check(count(all, EffectKind::hit) == 1U && count(all, EffectKind::shot) == most / 2U - 1U,
              "hits come first and bullets last" + name);
        check(of_mines(mines, view).size() == most / 2U, "mines alone take half, too" + name);
    }
    // What the camera cannot see takes no place.
    auto far = shots;
    for (auto &each : far) each.motion.position.x += 30.0F;
    far.push_back(shot(3, 0, 0, 30));
    const auto seen = of_shots(far, view_at(hd::LightingQuality::low));
    check(seen.size() == 1U && near(seen[0].light.position[0], -0.07),
          "shots outside the view are dropped before counting");
}

void blinking_mines_do_not_take_turns() {
    const auto view = view_at(hd::LightingQuality::low); // room for two mines
    for (int beat = 0; beat < 10; ++beat) {
        std::vector<Mine> field;
        for (int i = 0; i < 5; ++i)
            field.push_back(mine(i % 2 == 0 ? 0 : 3, 0.4F * static_cast<float>(5 - i), 0.0F,
                                 (beat + i * 3) % 10));
        const auto lights = of_mines(field, view);
        check(lights.size() == 2U && near(lights[0].light.position[0], 0.4) &&
                  near(lights[1].light.position[0], 0.8) && lights[0].light.steady_rank &&
                  lights[1].light.steady_rank,
              "the two mines nearest to the middle stay, beat " + std::to_string(beat));
    }
}

// The lights of a car as RaceWorld::add_vehicle_lights makes them: two headlights, their
// fill and the tail light.
void drive(std::vector<hd::DynamicLightInput> &lights, float x, float y, int priority) {
    for (int i = 0; i < 4; ++i) {
        hd::DynamicLightInput lamp;
        lamp.kind = i < 2 ? hd::LightKind::spot : hd::LightKind::point;
        lamp.position = {x + (i == 3 ? -0.2F : 0.2F), y + (i == 0 ? 0.05F : -0.05F), 0.1F};
        lamp.direction = {1.0F, 0.0F, -0.09F};
        lamp.intensity = i < 2 ? 3.6F : 0.6F;
        lamp.range = i < 2 ? 5.0F : 1.2F;
        lamp.priority = priority - (i < 2 ? 0 : i == 2 ? 5 : 10);
        lights.push_back(lamp);
    }
}

void a_fight_never_takes_the_lamps_of_a_car() {
    hd::TrackLighting night;
    night.enabled = night.headlights = true;
    for (int i = 0; i < 30; ++i) {
        hd::EnvLight street;
        street.position = {0.1F * static_cast<float>(i - 15), 0.4F, 0.8F};
        street.affects_ground = i % 2 == 0;
        night.lights.push_back(street);
    }
    std::vector<Shot> shots;
    std::vector<Mine> mines;
    std::vector<Hit> hits;
    std::vector<simulation::FunNitroFlameRecord> flames;
    for (int i = 0; i < 8; ++i) {
        const float x = 0.4F * static_cast<float>(i - 4);
        shots.push_back(shot(7, x, -0.3F, i)), mines.push_back(mine(0, x, 0.3F));
        hits.push_back(hit(20, 0, x, 0.0F)), flames.push_back({{x, 0.1F, 0.1F}, 0U, 0U, 0U, 0U});
    }
    for (const auto quality :
         {hd::LightingQuality::low, hd::LightingQuality::medium, hd::LightingQuality::high})
        for (std::size_t cars = 1; cars <= 8U; ++cars) {
            std::vector<hd::DynamicLightInput> lamps;
            for (std::size_t i = 0; i < cars; ++i)
                drive(lamps, 0.45F * (static_cast<float>(i) - 3.5F), 0.0F, i == 0 ? 100 : 80);
            const auto view = view_at(quality);
            const auto kept = [&](const std::vector<hd::DynamicLightInput> &lights) {
                const auto block = hd::cull_and_pack_lights(night, view, lights);
                std::vector<std::size_t> found;
                for (std::size_t i = 0; i < lamps.size(); ++i)
                    for (int slot = 0; slot < block.counts[2]; ++slot) {
                        const auto &p = block.lights[static_cast<std::size_t>(slot)].pos_range;
                        if (p[0] == lamps[i].position[0] && p[1] == lamps[i].position[1] &&
                            p[2] == lamps[i].position[2])
                            found.push_back(i);
                    }
                return found;
            };
            const auto alone = kept(lamps);
            auto fight = lamps;
            const auto effects = effect_lights(
                {.shots = shots, .mines = mines, .hits = hits, .flames = flames}, view);
            check(!effects.empty(), "the fight has lights");
            for (const auto &effect : effects) fight.push_back(effect.light);
            check(!alone.empty() && kept(fight) == alone,
                  std::to_string(cars) + " cars keep their lamps in a fight at quality " +
                      std::to_string(static_cast<int>(quality)));
        }
}

} // namespace

int main() {
    every_mine_has_its_lamp();
    mines_blink_like_their_sprite();
    every_shot_has_its_light();
    every_hit_has_its_light();
    emp_on_a_car_does_not_strobe();
    a_destroyed_car_burns();
    two_explosions_have_shadows();
    lights_stay_on_their_road();
    lights_keep_the_layer_of_their_effect();
    a_salvo_is_one_light();
    each_boosting_car_has_one_glow();
    the_view_has_room_for_so_many();
    blinking_mines_do_not_take_turns();
    a_fight_never_takes_the_lamps_of_a_car();
    if (failures == 0) std::cout << "effect lights: all checks passed\n";
    return failures == 0 ? 0 : 1;
}

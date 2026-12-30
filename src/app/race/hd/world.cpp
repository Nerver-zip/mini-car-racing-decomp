#include "world.hpp"

#include "race/scene/projection.hpp"

#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/scene_state.hpp"
#include "mcr/render/fun_tracer_line.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_low_health_particle_position.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

namespace mcr::app::race {
namespace {

constexpr hd::Color white{1, 1, 1, 1};

hd::Color color_of(std::uint16_t word, float alpha = 1.0F) {
    return {static_cast<float>(word >> 11U) / 31.0F, static_cast<float>(word >> 5U & 63U) / 63.0F,
            static_cast<float>(word & 31U) / 31.0F, alpha};
}

// Layer 0 is the ground; everything else is a bridge or a ramp above it.
hd::Layer layer_of(int layer) { return layer == 0 ? hd::Layer::ground : hd::Layer::bridge; }

std::array<double, 9> pose_rot_3x3(double heading, double pitch, double roll) noexcept {
    const double ch = std::cos(heading), sh = std::sin(heading);
    const double cp = std::cos(pitch), sp = std::sin(pitch);
    const double cr = std::cos(roll), sr = std::sin(roll);
    return {
        ch * cr - sh * sp * sr, -sh * cp, ch * sr + sh * sp * cr,
        sh * cr + ch * sp * sr, ch * cp,  sh * sr - ch * sp * cr,
        -cp * sr,               sp,       cp * cr,
    };
}

std::array<double, 3> rot_mul(const std::array<double, 9> &r,
                              const std::array<double, 3> &v) noexcept {
    return {r[0] * v[0] + r[1] * v[1] + r[2] * v[2], r[3] * v[0] + r[4] * v[1] + r[5] * v[2],
            r[6] * v[0] + r[7] * v[1] + r[8] * v[2]};
}

std::array<double, 3> norm3(std::array<double, 3> v) noexcept {
    const double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    return l > 1e-9 ? std::array<double, 3>{v[0] / l, v[1] / l, v[2] / l}
                    : std::array<double, 3>{1.0, 0.0, 0.0};
}

bool brakes_lit(const simulation::OriginalVehicleState &state) noexcept {
    return state.ctrl_throttle < -0.08F;
}

// Where the lamp of one side shines, in the world. A little outward toe widens
// what the pair covers close to the car.
std::array<double, 3> beam_direction(const hd::VehicleLightRig &rig,
                                     const std::array<double, 9> &rot, std::size_t side) noexcept {
    const double cp = std::cos(rig.pitch_down_rad), sp = std::sin(rig.pitch_down_rad);
    const double ct = std::cos(rig.toe_out_rad), st = std::sin(rig.toe_out_rad);
    return norm3(rot_mul(rot, norm3({(side == 0U ? -st : st) * cp, ct * cp, -sp})));
}

hd::DynamicLightInput explosion_light(const std::array<double, 3> &at, int age, int layer) {
    const float decay = 1.0F - static_cast<float>(age) / 44.0F;
    hd::DynamicLightInput blast;
    blast.kind = hd::LightKind::point;
    blast.position = {static_cast<float>(at[0]), static_cast<float>(at[1]),
                      static_cast<float>(at[2]) + 0.14F};
    blast.color = {1.0F, 0.50F, 0.12F};
    blast.intensity = 5.5F * decay * decay;
    blast.range = 4.2F;
    blast.layer = layer == 0 ? 0 : 1;
    blast.priority = 120;
    return blast;
}
bool explosion_lit(int age) noexcept { return age >= 0 && age < 44; }

} // namespace

RaceWorld::RaceWorld(DriveScene &drive, hd::ArtStore &art)
    : drive_(drive), viewer_(drive.viewer), art_(art), painter_(art.painter()),
      ground_(art, viewer_.course.resource_id, viewer_.course.payload, viewer_.course.encoded,
              viewer_.options.course_file ? std::optional{viewer_.options.course_art}
                                          : std::nullopt),
      models_(painter_, viewer_.samples) {
    noise_ = painter_.upload({hd::PixelFormat::r8, render::kNativeSmokeNoiseWidth,
                              render::kNativeSmokeNoiseRows, 1,
                              std::as_bytes(std::span(viewer_.smoke_noise_table)), true});
    noise_.smooth = true;
    // All effects are one entry. Loading it at the first lamp or smoke would hold up that frame.
    (void)art_.effect_bank(0U);
    const auto &sprites = viewer_.sprites;
    if (sprites.homing_mesh) projectiles_[1] = part_mesh(*sprites.homing_mesh);
    if (sprites.missile_mesh) projectiles_[3] = part_mesh(*sprites.missile_mesh);
    if (sprites.swarmer_mesh) projectiles_[5] = part_mesh(*sprites.swarmer_mesh);
    if (sprites.emp_missile_mesh) projectiles_[6] = part_mesh(*sprites.emp_missile_mesh);
    if (viewer_.weapon_lookup)
        for (std::size_t bank = 0; bank < beams_.size(); ++bank) {
            std::vector<std::uint8_t> rgba;
            for (std::size_t i = 0; i < 1024U; ++i) {
                const float a = std::min<float>(viewer_.weapon_lookup->alpha[i], 8.0F) / 8.0F;
                const auto index = std::min<std::size_t>(viewer_.weapon_lookup->intensity[i], 31U);
                const auto c = color_of(viewer_.weapon_palettes[bank][index]);
                for (const float v : {c[0] * a, c[1] * a, c[2] * a, a})
                    rgba.push_back(static_cast<std::uint8_t>(std::lround(v * 255.0F)));
            }
            beams_[bank] = painter_.upload(
                {hd::PixelFormat::rgba8, 64, 16, 1, std::as_bytes(std::span(rgba)), false});
        }
    const char *env_lighting = std::getenv("MCR_DYNAMIC_LIGHTING");
    const bool env_disabled = env_lighting && std::string_view(env_lighting) == "0";
    if (!viewer_.options.disable_lighting && !env_disabled) {
        try {
            if (auto loaded = hd::load_track_lighting(viewer_.options.course_file,
                                                      viewer_.options.lighting_file);
                loaded && loaded->config.enabled) {
                std::optional<hd::SurfaceGbuf> gbuf;
                bool studio_gbuf = false;
                if (!loaded->gbuffer_path.empty()) {
                    try {
                        gbuf = hd::load_surface_gbuf(loaded->gbuffer_path);
                        studio_gbuf = gbuf.has_value();
                    } catch (const std::exception &error) {
                        std::cerr << "dynamic_lighting_gbuf=fallback reason=" << error.what()
                                  << '\n';
                    }
                }
                if (!gbuf) {
                    const auto &area = ground_.codes().area;
                    gbuf = hd::build_fallback_gbuf(viewer_.course.payload, drive_.camera_matrix,
                                                   drive_.course_camera_offsets(), area.x, area.y,
                                                   area.width, area.height, 4);
                }
                if (gbuf && gbuf->valid()) {
                    gbuf_geom_ = painter_.upload(
                        {hd::PixelFormat::rgba8, gbuf->width, gbuf->height, 1,
                         std::as_bytes(std::span(gbuf->geom_rgba)), false});
                    gbuf_albedo_ = painter_.upload(
                        {hd::PixelFormat::rgba8, gbuf->width, gbuf->height, 1,
                         std::as_bytes(std::span(gbuf->albedo_rgba)), false});
                    gbuf_rect_ = {static_cast<float>(gbuf->origin_x),
                                  static_cast<float>(gbuf->origin_y),
                                  static_cast<float>(gbuf->map_width),
                                  static_cast<float>(gbuf->map_height)};
                    gbuf_z_min_ = gbuf->z_min;
                    gbuf_z_max_ = gbuf->z_max;
                    has_gbuf_ = true;
                }
                // Last, so a failure above leaves the race without any of it.
                lighting_ = std::move(loaded->config);
                std::cout << "dynamic_lighting=on headlights=" << (lighting_->headlights ? 1 : 0)
                          << " env_lights=" << lighting_->lights.size()
                          << " gbuf=" << (studio_gbuf ? "studio" : "fallback")
                          << " quality=" << static_cast<int>(viewer_.options.lighting_quality)
                          << '\n';
            }
        } catch (const std::exception &error) {
            hd::Painter::release(gbuf_geom_);
            hd::Painter::release(gbuf_albedo_);
            has_gbuf_ = false;
            std::cerr << "dynamic_lighting=off reason=" << error.what() << '\n';
        }
    }
}

RaceWorld::~RaceWorld() {
    hd::Painter::release(gbuf_geom_);
    hd::Painter::release(gbuf_albedo_);
    hd::Painter::release(noise_);
    for (auto &beam : beams_) hd::Painter::release(beam);
}

// ---- places and depths ----------------------------------------------------

hd::Point RaceWorld::to_map(const Position &p) const {
    const auto &m = drive_.camera_matrix;
    const auto offsets = drive_.course_camera_offsets();
    return {m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3] - offsets[0],
            offsets[1] - (m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7])};
}

hd::Point RaceWorld::place(const Position &p) const {
    if (shot_->view.hard)
        if (const auto at = render::project_original_race_world_point(
                p, drive_.camera_matrix, drive_.course_camera_offsets()))
            return {static_cast<double>((*at)[0]), static_cast<double>((*at)[1])};
    return to_map(p);
}

hd::Point RaceWorld::car_place(const Position &p) const {
    const int height = drive_.viewport_height;
    if (shot_->view.hard)
        if (const auto at = render::project_original_race_camera_anchor(
                {static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])},
                drive_.camera_matrix, drive_.course_camera_offsets(), 640, height))
            return {(*at)[0] + 320.0, static_cast<double>((*at)[1] + height / 2)};
    return to_map(p);
}

std::optional<std::int32_t> RaceWorld::depth_of(const Position &p) const {
    const auto &m = drive_.camera_matrix;
    const auto offsets = drive_.course_camera_offsets();
    const auto found = render::project_affine_queue_point_bounded(
        {{m[0], m[1], m[2]}, m[3], {m[4], m[5], m[6]}, m[7], offsets[0], offsets[1]},
        {static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])});
    return found ? std::optional{found.point.depth} : std::nullopt;
}

RaceWorld::Position RaceWorld::body_of(const simulation::OriginalVehicleState &state) const {
    const auto anchor = render::original_race_camera_anchor(
        {state.pos_x, state.pos_y, state.pos_z},
        {state.forward_x, state.forward_y, state.forward_z}, drive_.camera_center);
    if (!anchor) throw std::runtime_error("the race camera has no place to follow");
    return {(*anchor)[0], (*anchor)[1], (*anchor)[2]};
}

// ---- small pieces ----------------------------------------------------------

void RaceWorld::sprite(const Effect &effect) {
    if (!effect.bank || !*effect.bank || effect.frame >= (*effect.bank)->frames.size()) return;
    const auto first = art_.effect_bank((*effect.bank)->offset);
    const auto *image = first ? art_.find(357U, *first + effect.frame) : nullptr;
    if (!image) return;
    const double x = effect.at[0] + image->x, y = effect.at[1] + image->y;
    const float dark = effect.darkens ? 1.0F : 0.0F;
    painter_.quad(hd::Paint::sprite, image,
                  {painter_.corner({x, y}, 0, 0, white, dark),
                   painter_.corner({x + image->w, y}, 1, 0, white, dark),
                   painter_.corner({x + image->w, y + image->h}, 1, 1, white, dark),
                   painter_.corner({x, y + image->h}, 0, 1, white, dark)},
                  effect.layer);
}

void RaceWorld::shadow(const std::array<hd::Point, 4> &s, hd::Layer layer) {
    const double wide = std::hypot(s[3][0] - s[0][0], s[3][1] - s[0][1]);
    const double tall = std::hypot(s[1][0] - s[0][0], s[1][1] - s[0][1]);
    if (wide < 1 || tall < 1) return;
    // Grow the quad by an output pixel so its smooth edge has room.
    const double grow = shot_->view.hard ? 0.0 : 1.0 / painter_.view().scale();
    const double gu = grow / wide, gv = grow / tall;
    const auto flat = drive_.race_shadow_color();
    // The course's colour replaces the road. Headlights change the road's
    // brightness, so the shadow has to darken what is there instead.
    const auto color = flat && !lighting_ ? color_of(*flat) : hd::Color{0, 0, 0, 0.5F};
    const auto at = [&](double u, double v) {
        return painter_.corner({s[0][0] + (s[3][0] - s[0][0]) * u + (s[1][0] - s[0][0]) * v,
                                s[0][1] + (s[3][1] - s[0][1]) * u + (s[1][1] - s[0][1]) * v},
                               static_cast<float>(u), static_cast<float>(v), color, 1.0F);
    };
    painter_.quad(hd::Paint::solid, nullptr,
                  {at(-gu, -gv), at(1 + gu, -gv), at(1 + gu, 1 + gv), at(-gu, 1 + gv)}, layer);
}

void RaceWorld::add_skid(const simulation::SkidMarkSegment &g) {
    skid_random_ = skid_random_ * 1664525U + 1013904223U;
    skids_.push_back({to_map({g.x0, g.y0, g.z0}), to_map({g.x1, g.y1, g.z1}), g.created_tick,
                      3600 + static_cast<int>((skid_random_ >> 8U) % 600U),
                      g.surface_material == 0});
}

void RaceWorld::draw_skids() {
    const auto tick = shot_->stepped.tick;
    while (!skids_.empty() && skids_.front().born + 4200U < tick) skids_.pop_front();
    const auto &view = painter_.view();
    const bool hard = view.hard;
    const auto settle = [&](hd::Point p) {
        return hard ? hd::Point{std::floor(p[0] + 0.5), std::floor(p[1] + 0.5)} : p;
    };
    for (const auto &s : skids_) {
        const double left = s.life - (static_cast<double>(tick) - static_cast<double>(s.born));
        if (left <= 0) continue;
        const auto a = settle(s.from), b = settle(s.to);
        const double x = (a[0] + b[0]) / 2 - view.shown.x, y = (a[1] + b[1]) / 2 - view.shown.y;
        if (x < -40 || y < -40 || x > view.shown.width + 40 || y > view.shown.height + 40) continue;
        double dx = b[0] - a[0], dy = b[1] - a[1];
        const double length = std::hypot(dx, dy);
        if (length < 1e-3 || length > 40) continue;
        dx /= length, dy /= length;
        // The original stamps 2x2 blocks: a line two pixels wide.
        constexpr double half = 1.0;
        const double pad = hard ? 0.0 : 1.0 / view.scale(), corner = hard ? 1.0 : 0.0;
        const hd::Color color{33 / 255.0F, 32 / 255.0F, 33 / 255.0F,
                              static_cast<float>(std::min(1.0, left / 1200.0))};
        const auto point = [&](double along, double across) {
            // Ends are not faded, so neighbouring segments join.
            return painter_.corner({a[0] + dx * along - dy * across + corner,
                                    a[1] + dy * along + dx * across + corner},
                                   0.5F, static_cast<float>((across + half) / (2 * half)), color);
        };
        painter_.quad(hd::Paint::solid, nullptr,
                      {point(0, -half - pad), point(length, -half - pad), point(length, half + pad),
                       point(0, half + pad)},
                      s.ground ? hd::Layer::ground : hd::Layer::bridge);
    }
}

void RaceWorld::draw_dot(const Position &p, hd::Color color) {
    const auto at = place(p);
    painter_.rectangle(hd::Paint::plain, nullptr, {at[0] - 1, at[1] - 1, 3, 3}, color);
}

// ---- smoke -----------------------------------------------------------------

void RaceWorld::draw_smoke_trail(std::size_t wheel) {
    auto trail = drive_.render_smoke_pool->wheel_trail_puffs(wheel);
    if (trail.size() > 12U) trail.resize(12U);
    if (trail.size() < 2U) return;
    struct Side {
        hd::Point left, right;
        float alpha, row;
    };
    std::vector<Side> sides;
    for (std::size_t i = 0; i < trail.size(); ++i) {
        const auto &p = trail[i];
        const double half = (24.0 - p.lifetime) / 24.0 *
                            static_cast<double>(render::native_smoke_kind_scale(p.kind));
        const double ox = -p.dir_y * half, oy = p.dir_x * half;
        const bool end = i == 0U || i + 1U == trail.size();
        sides.push_back({to_map({p.x + ox, p.y + oy, p.z}), to_map({p.x - ox, p.y - oy, p.z}),
                         end ? 0.0F : static_cast<float>(p.lifetime) / 24.0F,
                         static_cast<float>(p.sequence) * 256.0F / 20.0F});
    }
    for (std::size_t i = 0; i + 1U < sides.size(); ++i) {
        const auto &a = sides[i], &b = sides[i + 1U];
        const auto rgb = render::native_smoke_kind_rgb565_components(trail[i].kind, false);
        const hd::Color c{static_cast<float>(rgb[0] >> 11U) / 31.0F,
                          static_cast<float>(rgb[1] >> 5U) / 63.0F,
                          static_cast<float>(rgb[2]) / 31.0F, 1.0F};
        auto c0 = painter_.corner(a.left, 1.0F, a.row, c, a.alpha);
        auto c1 = painter_.corner(b.left, 1.0F, b.row, c, b.alpha);
        auto c2 = painter_.corner(b.right, 31.0F, b.row, c, b.alpha);
        auto c3 = painter_.corner(a.right, 31.0F, a.row, c, a.alpha);
        c0.world[2] = c3.world[2] = static_cast<float>(trail[i].z);
        c1.world[2] = c2.world[2] = static_cast<float>(trail[i + 1U].z);
        painter_.quad(hd::Paint::smoke, &noise_, {c0, c1, c2, c3}, layer_of(trail[i].layer));
    }
}

// ---- explosions and wreck parts --------------------------------------------

Model RaceWorld::part(const render::DestructionParticle &piece, const DestructionGeometry &geometry,
                      const LoadedVehicle &vehicle) {
    const auto view =
        render::destruction_object_base_view_matrix(captured_a1_main_matrix(), piece.object_index);
    return part_model(geometry[piece.object_index - 5U], view,
                      render::destruction_record_angles(piece),
                      place({piece.x, piece.y, piece.z}), layer_of(piece.layer),
                      [&](std::uint8_t selector) {
                          return piece.object_index <= 9U    ? art_.find(hd::program_art, 0U)
                                 : piece.object_index == 10U ? art_.find(hd::program_art, 1U)
                                                             : art_.find(vehicle.dat_resource,
                                                                         selector);
                      },
                      lighting_ ? std::optional<Position>{{piece.x, piece.y, piece.z}}
                                : std::nullopt);
}

void RaceWorld::draw_explosion() {
    const auto &wreck = drive_.destruction;
    // The original data for this path is verified for one car and course.
    if (wreck.active && viewer_.destruction_geometry && viewer_.destruction_assets &&
        viewer_.course.resource_id == canonical_course_resource &&
        viewer_.vehicle.model == canonical_vehicle_model) {
        std::vector<const render::DestructionParticle *> pieces;
        for (const auto &p : wreck.particles)
            if (p.active && p.object_index >= 7U && p.object_index < 14U) pieces.push_back(&p);
        const auto depth = [&](const auto *p) {
            const auto &m = drive_.camera_matrix;
            return p->x * m[4] + p->y * m[5] + p->z * m[6];
        };
        std::stable_sort(pieces.begin(), pieces.end(),
                         [&](const auto *a, const auto *b) { return depth(a) > depth(b); });
        for (const auto *piece : pieces)
            models_.draw(part(*piece, *viewer_.destruction_geometry, viewer_.vehicle));
    }
    const auto &fire = wreck.fireball_sprite;
    const auto &bank = viewer_.sprites.fire_sprite_bank;
    if (!fire.active || !bank) return;
    const auto frame =
        render::destruction_fireball_frame_index(drive_.hud.explosion_age, bank->frames.size());
    if (!frame) return;
    auto at = place({fire.x, fire.y,
                     fire.z + (wreck.active ? 0.0 : drive_.hud.explosion_age * 0.00015)});
    if (wreck.active) at[0] -= 9, at[1] += 3;
    sprite({&bank, *frame, at, layer_of(fire.layer)});
}

void RaceWorld::queue_debris() {
    auto &fleet = drive_.fleet;
    if (!viewer_.grid_session || !viewer_.destruction_assets || fleet.states.empty()) return;
    const bool per_driver = viewer_.frontend_record && viewer_.frontend_record->has_driver_scenes();
    for (std::size_t i = 0; i < fleet.debris.size(); ++i) {
        const bool own = !per_driver && i == 0U;
        const auto scene = own ? 0U : fleet.scene_for_driver[i];
        const auto &vehicle = own ? viewer_.vehicle : fleet.scenes.at(scene);
        const auto &geometry = own ? viewer_.destruction_geometry : fleet.fragments.at(scene);
        if (!geometry) continue;
        for (const auto &piece : fleet.debris[i]) {
            if (!piece.active || piece.object_index < 5U ||
                piece.object_index >= 5U + geometry->size())
                continue;
            const auto depth = depth_of({piece.x, piece.y, piece.z});
            if (depth)
                add(*depth, [this, &piece, &geometry, &vehicle] {
                    models_.draw(part(piece, *geometry, vehicle));
                });
        }
    }
}

// ---- effects ---------------------------------------------------------------

void RaceWorld::draw_loose_effects() {
    const auto &art = viewer_.sprites;
    const auto &visuals = drive_.visuals;
    const auto &active = shot_->active;
    for (const auto &spark : visuals.collision_sparks) {
        if (active.tick < spark.tick) continue;
        const auto age = active.tick - spark.tick;
        sprite({&art.spark_sprite_bank, static_cast<std::size_t>(age < 5U ? 0U : 1U + (age - 5U) / 6U),
                place({spark.position[0], spark.position[1], spark.position[2]})});
    }
    if (visuals.ground_flag || visuals.flag_carried) {
        const auto &carried = visuals.carried_position;
        const auto at = visuals.ground_flag
                            ? Position{visuals.ground_flag->position.x,
                                       visuals.ground_flag->position.y,
                                       visuals.ground_flag->position.z}
                        : carried ? Position{carried->x, carried->y, carried->z + 0.2}
                                  : Position{active.pos_x, active.pos_y, active.pos_z + 0.2};
        sprite({&art.slot12_sprite_bank, 0U, place(at)});
    }
}

// Plumes of damaged cars, impacts, flames, pickups and the starting lamps.
// The original queues them in this order and takes the later one first where
// two have the same depth.
void RaceWorld::queue_effects() {
    const auto &art = viewer_.sprites;
    const auto &visuals = drive_.visuals;
    struct Queued {
        Effect effect;
        std::int32_t depth;
    };
    std::vector<Queued> plumes, effects;
    if (art.low_health_sprite_bank) {
        const auto frames = static_cast<std::int32_t>(art.low_health_sprite_bank->frames.size());
        for (const auto &car : drive_.fleet.effect_sources(shot_->stepped)) {
            if (car.low_health_emitter_history_size < 24U) continue;
            for (const auto &p : car.low_health.particles()) {
                if (!p.active || !p.velocity_known) continue;
                const auto at = simulation::original_low_health_particle_position(
                    p.age, 120, frames, {}, p.velocity, car.low_health_emitter_history);
                if (!at) continue;
                const Position where{at->position[0], at->position[1], at->position[2]};
                if (const auto depth = depth_of(where))
                    plumes.push_back({{&art.low_health_sprite_bank, at->frame, place(where),
                                       layer_of(p.layer), true},
                                      *depth});
            }
        }
    }
    const auto queue = [&](const auto &position, const std::optional<formats::Bm15SpriteBank> &bank,
                           std::size_t frame, hd::Layer layer, bool biased, bool darkens = false) {
        const Position where{position[0], position[1], position[2]};
        const auto depth = depth_of(where);
        const auto key = !depth ? 0 : biased ? render::original_biased_scene_depth(*depth) : *depth;
        effects.push_back({{&bank, frame, place(where), layer, darkens}, key});
    };
    if (viewer_.grid_session) {
        for (auto &plume : plumes)
            effects.push_back({plume.effect, render::original_biased_scene_depth(plume.depth)});
    } else {
        std::reverse(plumes.begin(), plumes.end());
        std::stable_sort(plumes.begin(), plumes.end(),
                         [](const auto &a, const auto &b) { return a.depth < b.depth; });
        for (const auto &plume : plumes) sprite(plume.effect);
        for (const auto &hit : visuals.laser_impact_visuals)
            sprite({&art.laser_impact_sprite_bank, hit.frame,
                    place({hit.position[0], hit.position[1], hit.position[2]}),
                    layer_of(hit.layer)});
    }
    for (const auto &flame : visuals.nitro_flames)
        queue(flame.position, art.slot12_sprite_bank, flame.frame, layer_of(flame.layer), false);
    if (viewer_.grid_session)
        for (const auto &hit : visuals.laser_impact_visuals)
            queue(hit.position, art.laser_impact_sprite_bank, hit.frame, layer_of(hit.layer), true);
    for (const auto &hit : visuals.emp_impact_visuals) {
        const std::optional<formats::Bm15SpriteBank> *bank{};
        switch (hit.effect_id) {
        case 11U: bank = &art.impact_slot11_sprite_bank; break;
        case 12U: bank = &art.slot12_sprite_bank; break;
        case 13U: bank = &art.impact_slot13_sprite_bank; break;
        case 14U: bank = viewer_.grid_session ? &art.fire_slot14_sprite_bank : nullptr; break;
        case 15U: bank = &art.emp_hit_sprite_bank; break;
        case 16U: bank = &art.laser_impact_sprite_bank; break;
        case 18U: bank = &art.emp_active_sprite_bank; break;
        case 19U: bank = &art.impact_slot19_sprite_bank; break;
        case 20U: bank = &art.impact_slot20_sprite_bank; break;
        case 24U: bank = viewer_.grid_session ? &art.fire_sprite_bank : nullptr; break;
        default: break;
        }
        if (bank)
            queue(hit.position, *bank, hit.frame, layer_of(hit.layer), hit.biased_depth,
                  hit.effect_id == 60U);
    }
    pickups_.clear();
    for (const auto &pickup : visuals.versus_pickup_visuals) {
        const bool bonus = pickup.effect_id == 60U;
        pickups_.push_back({bonus ? &art.attack_bonus_pickup_sprite_bank : &art.armor_sprite_bank,
                            pickup.frame,
                            place({pickup.position[0], pickup.position[1], pickup.position[2]}),
                            layer_of(pickup.layer), bonus});
    }
    std::reverse(pickups_.begin(), pickups_.end());
    if (const auto lamps = drive_.hud.lamps) {
        const auto lamp = [&](const formats::AsphaltDuellCoursePoint &p, std::size_t frame) {
            queue(std::array{p.x, p.y, p.z}, art.lamp_sprite_bank, frame, hd::Layer::open, true);
        };
        for (std::size_t g = 0; g < viewer_.course.payload.gantry_light_count(); ++g) {
            const auto set = viewer_.course.payload.gantry_light_set(g);
            if (!set) continue;
            if (lamps & simulation::kLampRed) lamp(set->red, 0U);
            if (lamps & simulation::kLampYellow) lamp(set->yellow, 0U);
            if (lamps & simulation::kLampGreen) lamp(set->green, 1U);
        }
    }
    for (auto item = effects.rbegin(); item != effects.rend(); ++item)
        add(item->depth, [this, effect = item->effect] { sprite(effect); }, true);
}

// ---- projectiles -----------------------------------------------------------

const DestructionRenderMesh *RaceWorld::projectile(int weapon) const {
    if (weapon < 0 || static_cast<std::size_t>(weapon) >= projectiles_.size()) return nullptr;
    const auto &mesh = projectiles_[static_cast<std::size_t>(weapon)];
    return mesh ? &*mesh : nullptr;
}

void RaceWorld::draw_projectile_shadows() {
    for (const auto &shot : drive_.visuals.projectile_shots) {
        const auto *mesh = projectile(shot.weapon_id);
        const auto angles = render::original_weapon_mesh_angles(
            shot.motion.direction, shot.follows_ground, shot.visual_ground_correction);
        if (!mesh || !angles) continue;
        const auto basis = render::original_weapon_mesh_view_basis(
            captured_a1_main_matrix(), shot.weapon_id == 5 ? 0.9F : 1.4F);
        const auto m = render::destruction_mesh_instance_matrix(basis, 1.0, *angles);
        double left = 1e9, top = 1e9, right = -1e9, bottom = -1e9;
        for (const auto &v : mesh->vertices) {
            left = std::min(left, v.position[0]), right = std::max(right, v.position[0]);
            top = std::min(top, v.position[1]), bottom = std::max(bottom, v.position[1]);
        }
        const auto &p = shot.motion.position;
        const auto at = place({p.x, p.y, p.z});
        // The sun moves the shadow of a flying projectile by 100 pixels per unit.
        const double shift = -std::max(0.0, static_cast<double>(p.z - shot.ground_height)) * 100.0;
        const auto point = [&](double x, double y) {
            return hd::Point{at[0] + (m[0] * x + m[1] * y) * 0.5 / 256.0 + shift,
                             at[1] - (m[4] * x + m[5] * y) / 256.0 - shift};
        };
        shadow({point(left, top), point(left, bottom), point(right, bottom), point(right, top)},
               layer_of(shot.layer));
    }
}

void RaceWorld::draw_beam(const simulation::FunFrontProjectileWorld::Shot &shot) {
    const auto bank = render::original_weapon_quad_palette(shot.weapon_id);
    const double dx = shot.motion.direction.x, dy = shot.motion.direction.y;
    const double dz = shot.motion.direction.z;
    if (!bank || !beams_[*bank].id || (dx == 0.0 && dy == 0.0)) return;
    constexpr double words = 10430.3623046875; // in a radian
    const auto word = [](double angle) {
        return static_cast<std::uint16_t>(static_cast<std::int32_t>(angle * words));
    };
    const auto m = render::compose_original_weapon_visual_transform(
        drive_.camera_matrix,
        {word(std::atan2(dy, dx)), 0U, word(-std::atan2(dz, std::hypot(dx, dy)))});
    const auto &p = shot.motion.position;
    const auto at = place({p.x, p.y, p.z});
    const auto point = [&](double x, double y, float u, float v) {
        return painter_.corner({at[0] + (m[0] * x + m[1] * y) / 256.0,
                                at[1] - (m[4] * x + m[5] * y) / 256.0},
                               u, v, white);
    };
    painter_.quad(hd::Paint::sprite, &beams_[*bank],
                  {point(17, 4, 1, 0), point(-17, 4, 0, 0), point(-17, -4, 0, 1),
                   point(17, -4, 1, 1)},
                  layer_of(shot.layer));
}

void RaceWorld::draw_tracer(const simulation::FunFrontProjectileWorld::Shot &shot) {
    const auto &p = shot.motion.position, &d = shot.motion.direction;
    const std::array<float, 3> front{static_cast<float>(p.x), static_cast<float>(p.y),
                                     static_cast<float>(p.z)};
    const auto back = render::original_tracer_tail_point(
        front, {static_cast<float>(d.x), static_cast<float>(d.y), static_cast<float>(d.z)},
        shot.motion.speed);
    const auto a = place({front[0], front[1], front[2]}), b = place({back[0], back[1], back[2]});
    const double length = std::hypot(b[0] - a[0], b[1] - a[1]);
    if (length < 0.5) return;
    const double dx = (b[0] - a[0]) / length, dy = (b[1] - a[1]) / length;
    // One pixel wide, half opaque in the middle and clear at both ends.
    const double pad = shot_->view.hard ? 0.0 : 1.0 / painter_.view().scale();
    const auto point = [&](double along, double across, float alpha) {
        return painter_.corner({a[0] + dx * along - dy * across, a[1] + dy * along + dx * across},
                               0.5F, static_cast<float>(across + 0.5),
                               {1.0F, 240 / 255.0F, 128 / 255.0F, alpha});
    };
    for (const auto &[from, to, first, last] :
         {std::tuple{0.0, length / 2, 0.0F, 0.5F}, std::tuple{length / 2, length, 0.5F, 0.0F}})
        painter_.quad(hd::Paint::solid, nullptr,
                      {point(from, -0.5 - pad, first), point(to, -0.5 - pad, last),
                       point(to, 0.5 + pad, last), point(from, 0.5 + pad, first)},
                      layer_of(shot.layer));
}

// Sprites and beams that the original puts on the ground picture. The meshes,
// tracers and late beams of `queue_shots` share the queue with the cars.
void RaceWorld::draw_shots() {
    const auto &art = viewer_.sprites;
    for (const auto &item : drive_.visuals.refill_items) {
        const auto &p = item.placement.position;
        if (item.definition == 9U)
            sprite({&art.armor_sprite_bank, 0U, place({p.x, p.y, p.z})});
        else if (item.definition == 10U)
            sprite({&art.refill_sprite_bank, 0U, place({p.x, p.y, p.z + 0.01F})});
    }
    std::vector<const simulation::FunFrontProjectileWorld::Shot *> shots;
    for (const auto &shot : drive_.visuals.projectile_shots) shots.push_back(&shot);
    const auto depth = [&](const auto *shot) {
        const auto &p = shot->motion.position;
        return depth_of({p.x, p.y, p.z});
    };
    if (std::all_of(shots.begin(), shots.end(), [&](auto *s) { return depth(s).has_value(); })) {
        std::reverse(shots.begin(), shots.end());
        std::stable_sort(shots.begin(), shots.end(),
                         [&](auto *a, auto *b) { return *depth(a) < *depth(b); });
    }
    std::vector<Item> meshes, tracers, beams;
    for (const auto *found : shots) {
        const auto &shot = *found;
        const auto &p = shot.motion.position;
        const auto at = place({p.x, p.y, p.z});
        const auto key = depth(found).value_or(0);
        const bool late = !shot_->split && owner_depth_ && key > *owner_depth_;
        const std::uint8_t phase = late ? 2U : 0U;
        const auto *mesh = projectile(shot.weapon_id);
        const auto angles = render::original_weapon_mesh_angles(
            shot.motion.direction, shot.follows_ground, shot.visual_ground_correction);
        if (mesh && angles) {
            meshes.push_back({key, phase, [this, &shot, mesh, at, angles] {
                                  const auto basis = render::original_weapon_mesh_view_basis(
                                      captured_a1_main_matrix(), shot.weapon_id == 5 ? 0.9F : 1.4F);
                                  // Classic rounds the corners to samples; this is the
                                  // offset that comes closest to it.
                                  const hd::Point middle{at[0] + 0.25, at[1] - 0.25};
                                  models_.draw(part_model(*mesh, basis, *angles, middle,
                                                          layer_of(shot.layer), {}));
                              }});
        } else if (shot.weapon_id == 2 && art.plasma_sprite_bank) {
            sprite({&art.plasma_sprite_bank, 0U, at, layer_of(shot.layer)});
        } else if (const auto frame = render::original_quantum_sprite_frame(shot.lifetime);
                   shot.weapon_id == 7 && art.quantum_sprite_bank && frame) {
            sprite({&art.quantum_sprite_bank, *frame, at, layer_of(shot.layer)});
        } else if (shot.weapon_id == 9 && art.fragment_sprite_bank) {
            sprite({&art.fragment_sprite_bank, 0U, at, layer_of(shot.layer)});
        } else if (viewer_.weapon_lookup && render::original_weapon_quad_palette(shot.weapon_id)) {
            if (shot_->split || late)
                beams.push_back({key, phase, [this, &shot] { draw_beam(shot); }});
            else
                draw_beam(shot);
        } else if (shot.weapon_id == 0) {
            tracers.push_back({key, phase, [this, &shot] { draw_tracer(shot); }});
        } else {
            draw_dot({p.x, p.y, p.z}, white);
        }
    }
    // At one depth the beams come last, after the cars.
    for (auto *list : {&meshes, &tracers})
        for (auto &item : *list) queue_.push_back(std::move(item));
    late_beams_ = std::move(beams);
    for (const auto &mine : drive_.visuals.rear_mines) {
        const Position where{mine.x, mine.y, mine.z};
        const auto kind = static_cast<std::size_t>(mine.definition);
        if (mine.definition >= 0 && kind < art.rear_object_sprite_banks.size() &&
            art.rear_object_sprite_banks[kind]) {
            const auto &bank = art.rear_object_sprite_banks[kind];
            sprite({&bank, mine.animation_frame % bank->frames.size(), place(where),
                    hd::Layer::ground});
        } else {
            draw_dot(where, color_of(mine.definition == 0   ? 0xf800U
                                     : mine.definition == 1 ? 0x4208U
                                     : mine.definition == 2 ? 0x07e0U
                                                            : 0xf81fU));
        }
    }
}

// ---- cars ------------------------------------------------------------------

std::optional<RaceWorld::Car>
RaceWorld::prepare(const LoadedVehicle &vehicle, const simulation::OriginalVehicleState &state,
                   const simulation::OriginalVehicleParameters &parameters, const Position &anchor) {
    const auto angles = render::original_race_body_angles(
        state.yaw, state.pitch, state.roll, simulation::original_vehicle_visual_drift_roll(state));
    const CarPose pose{car_place(anchor),
                       angles.heading,
                       angles.pitch,
                       angles.roll,
                       render::original_visual_wheel_angle(state.visual_steer_angle, 1.3F),
                       render::original_visual_wheel_angle(state.wheel_spin, 2.0),
                       layer_of(state.surface_material),
                       anchor,
                       lighting_.has_value()};
    auto model = car_model(vehicle, pose, art_);
    if (!model) return std::nullopt;
    const auto shadow = render::original_race_shadow_pose(
        state.pitch, state.target_pitch, state.roll, state.target_roll, state.pos_z,
        state.forward_z,
        parameters.model_contact_anchors ? parameters.model_contact_anchors->center_offset : 0.0F,
        state.ground_z);
    auto corners = car_shadow(vehicle, *model, pose, shadow);
    std::optional<LampVisual> lamps;
    if (state.car_active) lamps = lamps_of(vehicle, pose, brakes_lit(state));
    return Car{std::move(*model), corners, pose.layer, lamps};
}

const hd::VehicleLightRig *RaceWorld::rig_of(const LoadedVehicle &vehicle) {
    if (!lighting_ || !lighting_->headlights || !vehicle.prepared_race_body_source) return nullptr;
    const auto [found, added] = rigs_.try_emplace(vehicle.dat_resource);
    if (added)
        found->second = hd::vehicle_light_rig(vehicle.model,
                                              vehicle.prepared_race_body_source->prepared_vertices,
                                              vehicle.mesh.faces);
    return &found->second;
}

std::optional<RaceWorld::LampVisual>
RaceWorld::lamps_of(const LoadedVehicle &vehicle, const CarPose &pose, bool braking) {
    const auto *rig = rig_of(vehicle);
    if (!rig) return std::nullopt;
    const auto rot = pose_rot_3x3(pose.heading, pose.pitch, pose.roll);
    LampVisual vis;
    vis.head_color = rig->headlight_color;
    vis.head_intensity = lighting_->headlight_scale;
    vis.braking = braking;
    vis.layer = pose.layer;
    for (std::size_t side = 0; side < 2U; ++side) {
        const auto wide = [](const std::array<float, 3> &p) { return Position{p[0], p[1], p[2]}; };
        const auto head = wide(rig->headlights[side]);
        const auto turned = rot_mul(rot, head);
        vis.head_at[side] = car_point(pose, head);
        vis.tail_at[side] = car_point(pose, wide(rig->taillights[side]));
        for (std::size_t i = 0; i < 3U; ++i)
            vis.head_pos[side][i] = pose.world_pos[i] + turned[i];
        vis.head_dir[side] = beam_direction(*rig, rot, side);
    }
    return vis;
}

void RaceWorld::add_vehicle_lights(const LoadedVehicle &vehicle,
                                   const simulation::OriginalVehicleState &state,
                                   const Position &anchor, int priority,
                                   std::vector<hd::DynamicLightInput> &out) {
    const auto *known = state.car_active ? rig_of(vehicle) : nullptr;
    if (!known) return;
    const auto &rig = *known;
    const auto angles = render::original_race_body_angles(
        state.yaw, state.pitch, state.roll, simulation::original_vehicle_visual_drift_roll(state));
    const auto rot = pose_rot_3x3(angles.heading, angles.pitch, angles.roll);
    const float scale = lighting_->headlight_scale;
    const auto world_pt = [&](const std::array<float, 3> &local) -> Position {
        const auto r = rot_mul(rot, {local[0], local[1], local[2]});
        return {anchor[0] + r[0], anchor[1] + r[1], anchor[2] + r[2]};
    };
    const int layer = state.surface_material == 0 ? 0 : 1;
    const bool braking = brakes_lit(state);

    for (std::size_t side = 0; side < 2U; ++side) {
        const auto lp = world_pt(rig.headlights[side]);
        const auto wdir = beam_direction(rig, rot, side);

        hd::DynamicLightInput spot;
        spot.kind = hd::LightKind::spot;
        spot.position = {static_cast<float>(lp[0]), static_cast<float>(lp[1]),
                         static_cast<float>(lp[2])};
        spot.color = rig.headlight_color;
        spot.intensity = rig.headlight_intensity * scale;
        spot.range = rig.headlight_range;
        spot.direction = {static_cast<float>(wdir[0]), static_cast<float>(wdir[1]),
                          static_cast<float>(wdir[2])};
        spot.inner_cone_deg = rig.inner_cone_deg;
        spot.outer_cone_deg = rig.outer_cone_deg;
        spot.spec_scale = 1.0F;
        spot.affects_ground = true;
        spot.affects_vehicles = true;
        spot.layer = layer;
        spot.priority = priority;
        out.push_back(spot);
    }

    // The beams meet the road a little ahead of the car. Their stray light fills the
    // road up to the bumper and ends where they take over. It comes from the same
    // height for every car, because very low lamps would leave the middle dark.
    const auto nose_w = world_pt({0.0F, rig.headlights[0][1], 0.07F});
    const auto apron_dir = norm3(rot_mul(rot, norm3({0.0, 0.50, -0.86})));
    hd::DynamicLightInput fill;
    fill.kind = hd::LightKind::spot;
    fill.position = {static_cast<float>(nose_w[0]), static_cast<float>(nose_w[1]),
                     static_cast<float>(nose_w[2])};
    fill.color = rig.headlight_color;
    fill.intensity = rig.fill_intensity * scale;
    fill.range = rig.fill_range;
    fill.direction = {static_cast<float>(apron_dir[0]), static_cast<float>(apron_dir[1]),
                      static_cast<float>(apron_dir[2])};
    fill.inner_cone_deg = 30.0F;
    fill.outer_cone_deg = 80.0F;
    fill.spec_scale = 0.2F;
    fill.affects_ground = true;
    fill.affects_vehicles = false;
    fill.road_only = true;
    fill.layer = layer;
    fill.priority = priority - 5;
    out.push_back(fill);

    // Rear red taillight / brake light spill onto the road and pursuing cars.
    const std::array<float, 3> tail_local{
        0.0F, 0.5F * (rig.taillights[0][1] + rig.taillights[1][1]) - 0.025F,
        0.5F * (rig.taillights[0][2] + rig.taillights[1][2])};
    const auto tail_w = world_pt(tail_local);
    hd::DynamicLightInput tail;
    tail.kind = hd::LightKind::point;
    tail.position = {static_cast<float>(tail_w[0]), static_cast<float>(tail_w[1]),
                     static_cast<float>(tail_w[2])};
    tail.color = {1.0F, 0.13F, 0.06F};
    tail.intensity = (braking ? 1.05F : 0.36F) * scale;
    tail.range = braking ? 1.45F : 0.95F;
    tail.spec_scale = 0.7F;
    tail.affects_ground = true;
    tail.affects_vehicles = true;
    tail.road_only = true;
    tail.layer = layer;
    tail.priority = priority - 10;
    out.push_back(tail);
}

void RaceWorld::draw_lamp_visual(const LampVisual &visual) {
    if (!lighting_ || !lighting_->headlights) return;
    // 1. Subtle short-range atmospheric beam mist right in front of the lamps
    // (complementary haze only; never extends past nearby barriers or replaces real lighting).
    const double beam_len = 0.85;
    const double near_half_w = 0.022;
    const double far_half_w = 0.16;
    const hd::Color haze{visual.head_color[0], visual.head_color[1], visual.head_color[2],
                         std::clamp(0.055F * visual.head_intensity, 0.02F, 0.08F)};
    for (std::size_t side = 0; side < 2U; ++side) {
        const auto &o = visual.head_pos[side];
        const auto &d = visual.head_dir[side];
        const auto lamp = to_map(o), at = visual.head_at[side];
        const auto beside = [&](const Position &p) {
            const auto shown = to_map(p);
            return hd::Point{shown[0] + at[0] - lamp[0], shown[1] + at[1] - lamp[1]};
        };
        // Horizontal perpendicular in XY plane for beam cone ribbon width.
        const double hlen = std::hypot(d[0], d[1]);
        const double sx = hlen > 1e-6 ? -d[1] / hlen : 0.0;
        const double sy = hlen > 1e-6 ? d[0] / hlen : 1.0;
        const Position tip{o[0] + d[0] * beam_len, o[1] + d[1] * beam_len, o[2] + d[2] * beam_len};
        const auto p0 = beside({o[0] - sx * near_half_w, o[1] - sy * near_half_w, o[2]});
        const auto p1 = beside({o[0] + sx * near_half_w, o[1] + sy * near_half_w, o[2]});
        const auto p2 = beside({tip[0] + sx * far_half_w, tip[1] + sy * far_half_w, tip[2]});
        const auto p3 = beside({tip[0] - sx * far_half_w, tip[1] - sy * far_half_w, tip[2]});
        painter_.quad(hd::Paint::glow, nullptr,
                      {painter_.corner(p0, -1.0F, 0.0F, haze, 1.0F),
                       painter_.corner(p1, 1.0F, 0.0F, haze, 1.0F),
                       painter_.corner(p2, 1.0F, 1.0F, haze, 1.0F),
                       painter_.corner(p3, -1.0F, 1.0F, haze, 1.0F)},
                      visual.layer);
    }
    // 2. Crisp emissive headlight & taillight lens cores, faded by view direction so front
    // lamps never poke through the windshield when viewing a car from behind (and vice versa).
    constexpr std::array<double, 3> kViewDir{0.664463, -0.664463, 0.342020};
    const auto smooth_vis = [](double d, double e0, double e1) -> float {
        const double t = std::clamp((d - e0) / (e1 - e0), 0.0, 1.0);
        return static_cast<float>(t * t * (3.0 - 2.0 * t));
    };
    const auto lens_quad = [&](const hd::Point &c, double radius_px, hd::Color col) {
        if (col[3] <= 0.02F) return;
        painter_.quad(hd::Paint::glow, nullptr,
                      {painter_.corner({c[0] - radius_px, c[1] - radius_px}, -1.0F, -1.0F, col, 0.0F),
                       painter_.corner({c[0] + radius_px, c[1] - radius_px}, 1.0F, -1.0F, col, 0.0F),
                       painter_.corner({c[0] + radius_px, c[1] + radius_px}, 1.0F, 1.0F, col, 0.0F),
                       painter_.corner({c[0] - radius_px, c[1] + radius_px}, -1.0F, 1.0F, col, 0.0F)},
                      visual.layer);
    };
    for (std::size_t side = 0; side < 2U; ++side) {
        const auto &d = visual.head_dir[side];
        const double fdot = d[0] * kViewDir[0] + d[1] * kViewDir[1] + d[2] * kViewDir[2];
        const float head_vis = smooth_vis(fdot, -0.15, 0.25);
        const float tail_vis = smooth_vis(-fdot, -0.15, 0.25);
        const hd::Color head_core{visual.head_color[0], visual.head_color[1], visual.head_color[2],
                                  std::clamp(0.78F * visual.head_intensity, 0.35F, 1.0F) * head_vis};
        const hd::Color tail_core{1.0F, 0.14F, 0.08F, (visual.braking ? 0.90F : 0.52F) * tail_vis};
        lens_quad(visual.head_at[side], 4.2, head_core);
        lens_quad(visual.tail_at[side], visual.braking ? 3.5 : 2.5, tail_core);
    }
}

void RaceWorld::setup_lighting(const hd::Painter::View &view, bool destroyed, std::size_t row) {
    if (!lighting_) {
        painter_.gbuffer(nullptr, nullptr);
        painter_.lighting(hd::disabled_lighting_block());
        return;
    }
    std::vector<hd::DynamicLightInput> dyn;
    dyn.reserve(40U);
    const auto &active = shot_->active;
    auto &fleet = drive_.fleet;
    const auto anchor_of = [&](std::size_t i) {
        const auto p = simulation::fun_render_anchor(fleet.states.at(i), fleet.parameters.at(i));
        return Position{p[0], p[1], p[2]};
    };
    if (!shot_->split && !destroyed && active.car_active) {
        add_vehicle_lights(viewer_.vehicle, active, body_of(active), 100, dyn);
    }
    const bool raced = fleet.ready && fleet.states.size() >= 2U;
    if (raced || shot_->split) {
        for (std::size_t i = 0; i < fleet.states.size(); ++i) {
            const bool subject = i == row;
            if (subject && !shot_->split) continue;
            if (fleet.states[i].car_active) {
                const auto &vehicle = fleet.scenes.at(fleet.scene_for_driver.at(i));
                add_vehicle_lights(vehicle, fleet.states[i], anchor_of(i), subject ? 100 : 80, dyn);
            } else if (i < fleet.championship_view_states.size() &&
                       explosion_lit(fleet.championship_view_states[i].explosion_age)) {
                dyn.push_back(explosion_light(anchor_of(i),
                                              fleet.championship_view_states[i].explosion_age,
                                              fleet.states[i].surface_material));
            }
        }
    }
    // The car of a single view is not in the loop above, in any kind of race.
    if (!shot_->split && destroyed && explosion_lit(drive_.hud.explosion_age)) {
        const auto &fire = drive_.destruction.fireball_sprite;
        const auto at = fire.active ? Position{fire.x, fire.y, fire.z} : body_of(active);
        dyn.push_back(explosion_light(at, drive_.hud.explosion_age, active.surface_material));
    }
    // Subtle warm exhaust glow for active nitro boost flames (capped at 2).
    for (std::size_t k = 0; k < std::min<std::size_t>(drive_.visuals.nitro_flames.size(), 2U);
         ++k) {
        const auto &flame = drive_.visuals.nitro_flames[k];
        hd::DynamicLightInput glow;
        glow.kind = hd::LightKind::point;
        glow.position = {static_cast<float>(flame.position[0]),
                         static_cast<float>(flame.position[1]),
                         static_cast<float>(flame.position[2]) + 0.04F};
        glow.color = {1.0F, 0.56F, 0.18F};
        glow.intensity = 1.05F;
        glow.range = 1.65F;
        glow.affects_ground = true;
        glow.affects_vehicles = true;
        glow.layer = flame.layer == 0 ? 0 : 1;
        glow.priority = 45;
        dyn.push_back(glow);
    }

    hd::CullView cull;
    cull.x = view.shown.x;
    cull.y = view.shown.y;
    cull.width = view.shown.width;
    cull.height = view.shown.height;
    cull.camera_matrix = drive_.camera_matrix;
    cull.camera_offsets = drive_.course_camera_offsets();
    cull.time_seconds = static_cast<double>(shot_->stepped.tick) / 120.0;
    cull.quality = viewer_.options.lighting_quality;
    cull.has_gbuf = has_gbuf_;
    cull.gbuf_rect = gbuf_rect_;
    cull.gbuf_z_min = gbuf_z_min_;
    cull.gbuf_z_max = gbuf_z_max_;

    const auto block = hd::cull_and_pack_lights(*lighting_, cull, dyn);
    painter_.gbuffer(has_gbuf_ ? &gbuf_geom_ : nullptr, has_gbuf_ ? &gbuf_albedo_ : nullptr);
    painter_.lighting(block);
}

// The original counts the car's visible pixels. Points across each face give
// the same answer without reading the picture back.
bool RaceWorld::hidden(const Model &model) const {
    const auto wanted = model.layer == hd::Layer::ground ? hd::CourseMask::hides_ground
                                                         : hd::CourseMask::hides_bridge;
    const auto covered = [&](double x, double y) {
        return (ground_.codes().at(static_cast<int>(std::floor(x)),
                                   static_cast<int>(std::floor(y))) &
                wanted) != 0;
    };
    for (const auto &face : model.faces) {
        double x = 0, y = 0;
        for (std::size_t i = 0; i < face.count; ++i)
            x += face.corners[i].pos[0] / face.count, y += face.corners[i].pos[1] / face.count;
        if (!covered(x, y)) return false;
        for (std::size_t i = 0; i < face.count; ++i)
            if (!covered((x + face.corners[i].pos[0]) / 2, (y + face.corners[i].pos[1]) / 2))
                return false;
    }
    return !model.faces.empty();
}

// A hidden car shows as an arrow. Its opacity advances with the simulation.
void RaceWorld::draw_arrow(const Model *subject) {
    const auto row = drive_.viewport_subject_row;
    const auto &state = shot_->active;
    auto &fleet = drive_.fleet;
    render::VehicleIndicator &arrow =
        shot_->split ? fleet.championship_view_states.at(row).indicator : drive_.hud.indicator;
    const auto body = render::original_race_body_angles(
        state.yaw, state.pitch, state.roll, simulation::original_vehicle_visual_drift_roll(state));
    const std::array angles{body.heading, body.pitch, body.roll};
    arrow.candidate.reset();
    if (subject && state.car_active)
        arrow.project(drive_.camera_matrix, angles, {320, drive_.viewport_height / 2});
    arrow.observe(shot_->viewport, subject && !hidden(*subject) ? 1U : 0U);
    if (arrow.alpha <= 0 || !arrow.vertices) return;
    const auto &vehicle =
        shot_->split ? fleet.scenes.at(fleet.scene_for_driver.at(row)) : viewer_.vehicle;
    models_.draw(arrow_model(drive_.camera_matrix, angles, car_place(body_of(state)),
                             vehicle.mesh.minimap_rgb),
                 static_cast<float>(arrow.alpha) / 255.0F);
}

// The ghost is a mark of an earlier lap and not a car on the road. So it has no lamps
// and takes no light: it is as easy to follow in the dark as under a lamp, and nobody
// takes it for an opponent.
void RaceWorld::draw_ghost() {
    if (!drive_.ghost_track) return;
    const auto steps = drive_.ghost_race_steps;
    const auto sample = drive_.ghost_track->sample(steps == 0U ? 0U : steps - 1U);
    if (!sample) return;
    const CarPose pose{car_place({sample->position[0], sample->position[1], sample->position[2]}),
                       sample->yaw,
                       sample->pitch,
                       sample->roll,
                       sample->steer,
                       sample->spin,
                       layer_of(sample->layer)};
    if (const auto model = car_model(viewer_.vehicle, pose, art_)) models_.draw(*model, 0.5F);
}

// ---- the queue -------------------------------------------------------------

void RaceWorld::add(std::int32_t depth, std::function<void()> draw, bool from_owner) {
    std::uint8_t phase = 0U;
    if (!shot_->split && owner_depth_)
        phase = from_owner ? render::effect_vehicle_draw_phase(depth, *owner_depth_)
                           : (depth > *owner_depth_ ? 2U : 0U);
    else if (!shot_->split)
        phase = from_owner ? 2U : 0U;
    queue_.push_back({depth, phase, std::move(draw)});
}

void RaceWorld::play(std::uint8_t phase) {
    for (const auto &item : queue_)
        if (item.phase == phase) item.draw();
}

void RaceWorld::queue_smoke() {
    const auto *smoke = drive_.render_smoke_pool;
    if (!smoke) return;
    const auto positions = smoke->scene_sort_positions();
    for (std::size_t wheel = simulation::OriginalSmokePool::kEmitterCount; wheel-- > 0U;) {
        if (wheel >= smoke->reserved_emitters() && positions[wheel] && owner_depth_) {
            const auto &p = *positions[wheel];
            if (const auto depth = depth_of({p[0], p[1], p[2]})) {
                add(render::original_biased_scene_depth(*depth),
                    [this, wheel] { draw_smoke_trail(wheel); }, true);
                continue;
            }
        }
        loose_trails_.push_back(wheel);
    }
}

void RaceWorld::draw(const Shot &shot) {
    shot_ = &shot;
    queue_.clear(), pickups_.clear(), cars_.clear(), loose_trails_.clear(), late_beams_.clear();
    subject_.reset();
    const auto &active = shot.active;
    auto &fleet = drive_.fleet;
    const auto row = drive_.viewport_subject_row;
    const bool grid = viewer_.grid_session && !fleet.states.empty();
    const auto anchor_of = [&](std::size_t i) {
        const auto p = simulation::fun_render_anchor(fleet.states.at(i), fleet.parameters.at(i));
        return Position{p[0], p[1], p[2]};
    };
    owner_depth_ = grid ? depth_of(anchor_of(row)) : depth_of(body_of(active));

    auto view = shot.view;
    const auto focus = car_place(body_of(active));
    view.shown.x = focus[0] - view.shown.width / 2, view.shown.y = focus[1] - shot.focus_y;
    if (view.hard) view.shown.x = std::floor(view.shown.x), view.shown.y = std::floor(view.shown.y);
    const bool destroyed = drive_.hud.explosion_age >= 0;
    setup_lighting(view, destroyed, row);
    painter_.view(view);
    painter_.mask(&ground_.mask());
    painter_.clear({0, 0, 0, 1});
    ground_.draw();
    draw_skids();
    draw_projectile_shadows();
    if (!viewer_.grid_session && destroyed) draw_explosion();
    draw_loose_effects();

    queue_smoke();
    queue_effects();
    queue_debris();
    draw_shots();

    // The player's own car has its place between the two parts of the queue.
    // Split views have no such car: everyone is in the queue.
    std::optional<Car> own;
    if (!shot.split) own = prepare(viewer_.vehicle, active, drive_.vehicle_parameters, body_of(active));
    const bool raced = fleet.ready && fleet.states.size() >= 2U;
    if (raced || shot.split) {
        cars_.reserve(fleet.states.size());
        for (std::size_t i = 0; i < fleet.states.size(); ++i) {
            const bool subject = i == row;
            if ((subject && !shot.split) || !fleet.states[i].car_active) continue;
            const auto &vehicle = fleet.scenes.at(fleet.scene_for_driver.at(i));
            const auto depth = depth_of(anchor_of(i));
            auto car = depth ? prepare(vehicle, fleet.states[i], fleet.parameters.at(i), anchor_of(i))
                             : std::nullopt;
            if (!car) continue;
            const auto at = cars_.size();
            cars_.push_back(std::move(*car));
            if (subject) subject_ = at;
            add(*depth, [this, at] {
                models_.draw(cars_[at].model);
                if (cars_[at].lamps) draw_lamp_visual(*cars_[at].lamps);
            });
        }
    }
    for (auto &beam : late_beams_) queue_.push_back(std::move(beam));

    for (const auto &car : cars_)
        if (car.shadow) shadow(*car.shadow, car.layer);
    if (own && own->shadow && !destroyed) shadow(*own->shadow, own->layer);
    for (const auto &pickup : pickups_) sprite(pickup);
    for (const auto wheel : loose_trails_) draw_smoke_trail(wheel);

    std::stable_sort(queue_.begin(), queue_.end(),
                     [](const auto &a, const auto &b) { return a.depth < b.depth; });
    // The ghost of a Time Trial is over the player when it is lower on screen.
    bool ghost_over = false;
    if (drive_.ghost_track) {
        const auto steps = drive_.ghost_race_steps;
        if (const auto ghost = drive_.ghost_track->sample(steps == 0U ? 0U : steps - 1U))
            ghost_over = car_place({ghost->position[0], ghost->position[1], ghost->position[2]})[1] >
                         focus[1];
        if (!ghost_over) draw_ghost();
    }
    play(0U);
    play(1U);
    if (own && !destroyed) {
        models_.draw(own->model);
        if (own->lamps) draw_lamp_visual(*own->lamps);
    }
    play(2U);
    if (ghost_over) draw_ghost();
    draw_arrow(own && !destroyed ? &own->model : subject_ ? &cars_[*subject_].model : nullptr);
    painter_.gbuffer(nullptr, nullptr);
    painter_.lighting(hd::disabled_lighting_block());
    painter_.mask(nullptr);
    shot_ = nullptr;
}

} // namespace mcr::app::race

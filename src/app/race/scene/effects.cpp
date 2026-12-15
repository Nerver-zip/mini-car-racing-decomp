#include "compositor.hpp"
#include "projection.hpp"

#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/scene_state.hpp"
#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_low_health_particle_position.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <utility>
#include <variant>

namespace mcr::app::race {

void RaceCompositor::draw_plumes() {
    // The deferred pass shares its order with the other type-1 records.
    // The direct pass draws immediately into the course raster.
    const bool deferred = owner_depth && *owner_depth;
    struct PlumeDraw {
        simulation::FunLowHealthParticlePosition value;
        std::uint8_t layer;
        std::int32_t depth;
    };
    std::vector<PlumeDraw> plume_draws;
    const auto offsets_for_plume = drive.course_camera_offsets();
    const render::AffineQueueProjection plume_projection{
        {drive.camera_matrix[0], drive.camera_matrix[1], drive.camera_matrix[2]},
        drive.camera_matrix[3],
        {drive.camera_matrix[4], drive.camera_matrix[5], drive.camera_matrix[6]},
        drive.camera_matrix[7],
        offsets_for_plume[0],
        offsets_for_plume[1]};
    const auto collect_plume = [&](const simulation::OriginalVehicleState &car) {
        if (!art.low_health_sprite_bank || car.low_health_emitter_history_size < 24U) return;
        for (const auto &particle : car.low_health.particles()) {
            if (!particle.active || !particle.velocity_known) continue;
            const auto position = simulation::original_low_health_particle_position(
                particle.age, 120,
                static_cast<std::int32_t>(art.low_health_sprite_bank->frames.size()), {},
                particle.velocity, car.low_health_emitter_history);
            if (!position) continue;
            const auto projected = render::project_affine_queue_point_bounded(
                plume_projection,
                {position->position[0], position->position[1], position->position[2]});
            if (projected)
                plume_draws.push_back({*position, particle.layer, projected.point.depth});
        }
    };
    for (const auto &car : fleet.effect_sources(stepped_state)) collect_plume(car);
    if (drive.qa_target_view) collect_plume(*drive.qa_target_view);
    if (!deferred) {
        // 0x424708 and 0x424825 take the later record first on ties.
        // queue_impacts already reverses the deferred list before its
        // stable depth sort. Reversing both times loses that tie break.
        std::reverse(plume_draws.begin(), plume_draws.end());
        std::stable_sort(plume_draws.begin(), plume_draws.end(),
                         [](const auto &a, const auto &b) { return a.depth < b.depth; });
    }
    for (const auto &draw : plume_draws) {
        const auto &sprite = art.low_health_sprite_bank->frames[draw.value.frame];
        const auto p = render::project_original_race_world_point(
            {draw.value.position[0], draw.value.position[1], draw.value.position[2]},
            drive.camera_matrix, drive.course_camera_offsets());
        if (!p) continue;
        const int left = (*p)[0] - viewer.course.camera[0] + sprite.x_offset;
        const int top = (*p)[1] - viewer.course.camera[1] + sprite.y_offset;
        std::optional<render::NativeVisibilityRuns> cover;
        if (viewer.course.visibility) {
            const auto built = render::build_native_visibility_runs(
                viewer.course.visibility->grid(),
                {left, top, left + sprite.width, top + sprite.height}, viewer.course.camera[0],
                viewer.course.camera[1]);
            if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
        }
        if (deferred) {
            // 0x40be1a marks the type-1 plume. 0x423a7b
            // adds 10000 before the signed queue sort.
            const auto key = render::original_biased_scene_depth(draw.depth);
            emp_sprites.push_back({sprite, art.low_health_sprite_bank->palette, std::move(cover),
                                   left, top, draw.layer, key,
                                   render::effect_vehicle_draw_phase(key, owner_depth->point.depth),
                                   0U, true});
            continue;
        }
        (void)render::composite_original_weapon_sprite(
            composited_raster_pixels, static_cast<std::int32_t>(viewer.course.raster.width),
            static_cast<std::int32_t>(viewer.course.raster.height), sprite,
            art.low_health_sprite_bank->palette, left, top, draw.layer, cover ? &*cover : nullptr,
            true);
    }
}

void RaceCompositor::queue_impacts() {
    // The Fun encounter uses a separate target fireball path.
    // Versus submits these attachments to the shared queue below.
    if (!viewer.grid_session && art.laser_impact_sprite_bank)
        for (const auto &effect : visuals.laser_impact_visuals) {
            if (effect.frame >= art.laser_impact_sprite_bank->frames.size()) continue;
            const auto &sprite = art.laser_impact_sprite_bank->frames[effect.frame];
            const auto projected = render::project_original_race_world_point(
                {effect.position[0], effect.position[1], effect.position[2]}, drive.camera_matrix,
                drive.course_camera_offsets());
            if (!projected) continue;
            const int left = (*projected)[0] - viewer.course.camera[0] + sprite.x_offset;
            const int top = (*projected)[1] - viewer.course.camera[1] + sprite.y_offset;
            std::optional<render::NativeVisibilityRuns> cover;
            if (viewer.course.visibility) {
                const auto built = render::build_native_visibility_runs(
                    viewer.course.visibility->grid(),
                    {left, top, left + sprite.width, top + sprite.height}, viewer.course.camera[0],
                    viewer.course.camera[1]);
                if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built))
                    cover = *runs;
            }
            (void)render::composite_original_weapon_sprite(
                composited_raster_pixels, static_cast<std::int32_t>(viewer.course.raster.width),
                static_cast<std::int32_t>(viewer.course.raster.height), sprite,
                art.laser_impact_sprite_bank->palette, left, top, effect.layer,
                cover ? &*cover : nullptr);
        }
    const auto emp_offsets = drive.course_camera_offsets();
    const render::AffineQueueProjection emp_projection{
        {drive.camera_matrix[0], drive.camera_matrix[1], drive.camera_matrix[2]},
        drive.camera_matrix[3],
        {drive.camera_matrix[4], drive.camera_matrix[5], drive.camera_matrix[6]},
        drive.camera_matrix[7],
        emp_offsets[0],
        emp_offsets[1]};
    const auto car_queue_depth = [&](const simulation::OriginalVehicleState &car) {
        const auto component = [&](double position, double forward) {
            return static_cast<float>(static_cast<double>(static_cast<float>(position)) -
                                      static_cast<double>(static_cast<float>(forward)) *
                                          drive.camera_center);
        };
        return render::project_affine_queue_point_bounded(emp_projection,
                                                          {component(car.pos_x, car.forward_x),
                                                           component(car.pos_y, car.forward_y),
                                                           component(car.pos_z, car.forward_z)});
    };
    const auto emp_owner_depth = owner_depth.value_or(car_queue_depth(active_state));
    std::optional<std::int32_t> emp_target_depth;
    if (drive.qa_target_view && drive.qa_target_view->car_active) {
        const auto target = car_queue_depth(*drive.qa_target_view);
        if (target) emp_target_depth = target.point.depth;
    }
    const auto queue_sprite = [&](const simulation::FunEmpImpactVisual &effect,
                                  const std::optional<formats::Bm15SpriteBank> &bank,
                                  bool ground = false) {
        if (!bank || effect.frame >= bank->frames.size()) return;
        const auto &sprite = bank->frames[effect.frame];
        const auto projected = render::project_original_race_world_point(
            {effect.position[0], effect.position[1], effect.position[2]}, drive.camera_matrix,
            drive.course_camera_offsets());
        if (!projected) return;
        const int left = (*projected)[0] - viewer.course.camera[0] + sprite.x_offset;
        const int top = (*projected)[1] - viewer.course.camera[1] + sprite.y_offset;
        if (viewer.grid_session && (left >= static_cast<int>(viewer.course.raster.width) ||
                                    top >= static_cast<int>(viewer.course.raster.height) ||
                                    left + sprite.width <= 0 || top + sprite.height <= 0))
            return;
        std::optional<render::NativeVisibilityRuns> cover;
        if (viewer.course.visibility) {
            const auto built = render::build_native_visibility_runs(
                viewer.course.visibility->grid(),
                {left, top, left + sprite.width, top + sprite.height}, viewer.course.camera[0],
                viewer.course.camera[1]);
            if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
        }
        const auto depth = render::project_affine_queue_point_bounded(
            emp_projection, {effect.position[0], effect.position[1], effect.position[2]});
        // FUN_00407a70 and FUN_0040fb10 publish type-1 +0x19.
        // FUN_00423a20 adds 10000 to flagged depths.
        const auto key = !depth ? 0
                         : effect.biased_depth
                             ? render::original_biased_scene_depth(depth.point.depth)
                             : depth.point.depth;
        const auto phase = ground ? render::NativeRaceEffectSprite::ground_phase
                           : depth && emp_owner_depth
                               ? render::effect_vehicle_draw_phase(key, emp_owner_depth.point.depth,
                                                                   emp_target_depth)
                               : 2U;
        emp_sprites.push_back({sprite, bank->palette, std::move(cover), left, top, effect.layer,
                               key, static_cast<std::uint8_t>(phase), effect.effect_id,
                               effect.effect_id == 60U});
    };
    // A flame is a type-1 scene sprite. VA 0x40c0bf sets the depth-list
    // flag and 0x40c0c3 clears the bias. A car can pass behind the flame.
    for (const auto &record : visuals.nitro_flames)
        queue_sprite({record.position, 12U, record.frame, record.layer, false},
                     art.slot12_sprite_bank);
    if (viewer.grid_session)
        for (const auto &effect : visuals.laser_impact_visuals) {
            queue_sprite({effect.position, 16U, effect.frame, effect.layer},
                         art.laser_impact_sprite_bank);
        }
    for (const auto &effect : visuals.emp_impact_visuals) {
        // Slot k is the k-th BM15 bank of DAT 357 (sprite-object index).
        const std::optional<formats::Bm15SpriteBank> *bank_slot = nullptr;
        switch (effect.effect_id) {
        case 11U: bank_slot = &art.impact_slot11_sprite_bank; break;
        case 12U: bank_slot = &art.slot12_sprite_bank; break;
        case 13U: bank_slot = &art.impact_slot13_sprite_bank; break;
        case 14U:
            if (viewer.grid_session)
                bank_slot = &art.fire_slot14_sprite_bank;
            break;
        case 15U: bank_slot = &art.emp_hit_sprite_bank; break;
        case 16U: bank_slot = &art.laser_impact_sprite_bank; break;
        case 18U: bank_slot = &art.emp_active_sprite_bank; break;
        case 19U: bank_slot = &art.impact_slot19_sprite_bank; break;
        case 20U: bank_slot = &art.impact_slot20_sprite_bank; break;
        case 24U:
            if (viewer.grid_session)
                bank_slot = &art.fire_sprite_bank;
            break;
        default: break;
        }
        if (!bank_slot) continue;
        queue_sprite(effect, *bank_slot);
    }
    // FUN_0040fb10 clears +0x0e even though it sets the +0x19 depth bias.
    // The list at +0x1ac0c is prepended, hence the same reversal below.
    for (const auto &pickup : visuals.versus_pickup_visuals)
        queue_sprite(pickup, pickup.effect_id == 60U ? art.attack_bonus_pickup_sprite_bank
                                                     : art.armor_sprite_bank, true);
    // FUN_00421170 queues DAT 357 object 160 after pickups. All three
    // calls to 0x424540 pass layer -1, sorted +0xe and biased +0x19.
    if (hud.lamps && art.lamp_sprite_bank) {
        const auto lamp = [&](const formats::AsphaltDuellCoursePoint &point, std::uint8_t frame) {
            queue_sprite({{point.x, point.y, point.z}, 160U, frame, 0xffU, true},
                         art.lamp_sprite_bank);
        };
        for (std::size_t g = 0; g < viewer.course.payload.gantry_light_count(); ++g) {
            const auto set = viewer.course.payload.gantry_light_set(g);
            if (!set) continue;
            if (hud.lamps & simulation::kLampRed) lamp(set->red, 0U);
            if (hud.lamps & simulation::kLampYellow) lamp(set->yellow, 0U);
            if (hud.lamps & simulation::kLampGreen) lamp(set->green, 1U);
        }
    }
    // The original merge takes the right run first at equal depth.
    std::reverse(emp_sprites.begin(), emp_sprites.end());

    visuals.emp_depth_trace.clear();
    if (std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr) {
        for (const auto &sprite : emp_sprites)
            visuals.emp_depth_trace.push_back(
                {sprite.effect_id, sprite.scene_depth, sprite.vehicle_phase});
        std::stable_sort(visuals.emp_depth_trace.begin(), visuals.emp_depth_trace.end(),
                         [](const auto &a, const auto &b) { return a[1] < b[1]; });
    }
    viewer.renderer.replace_race_effect_sprites(std::move(emp_sprites));
}

void RaceCompositor::draw_pickups_and_target() {
    const auto composite_bm15_sprite = [&](const formats::Bm15SpriteBank &bank,
                                           std::size_t frame_index, float wx, float wy, float wz) {
        if (bank.frames.empty()) return;
        const auto &sprite = bank.frames[frame_index % bank.frames.size()];
        const auto projected = render::project_original_race_world_point(
            {wx, wy, wz}, drive.camera_matrix, drive.course_camera_offsets());
        if (!projected) return;
        const int left = (*projected)[0] - viewer.course.camera[0] + sprite.x_offset;
        const int top = (*projected)[1] - viewer.course.camera[1] + sprite.y_offset;
        for (int y = 0; y < sprite.height; ++y) {
            const int py = top + y;
            if (py < 0 || py >= static_cast<int>(viewer.course.raster.height)) continue;
            for (int x = 0; x < sprite.width; ++x) {
                const int px = left + x;
                if (px < 0 || px >= static_cast<int>(viewer.course.raster.width)) continue;
                const auto pixel = static_cast<std::size_t>(y) * sprite.width + x;
                const auto packed = std::to_integer<unsigned>(sprite.alpha_nibbles[pixel / 2U]);
                const unsigned alpha = (pixel & 1U) ? packed & 15U : packed >> 4U;
                if (!alpha) continue;
                const auto index = std::to_integer<std::size_t>(sprite.color_indices[pixel]);
                if (index >= bank.palette.size()) continue;
                const auto src = bank.palette[index];
                auto &dst = composited_raster_pixels[static_cast<std::size_t>(py) *
                                                         viewer.course.raster.width +
                                                     px];
                if (alpha >= 8U) {
                    dst = src;
                    continue;
                }
                const unsigned inv = 8U - alpha;
                dst = static_cast<std::uint16_t>(
                    ((((src >> 11U) & 31U) * alpha + ((dst >> 11U) & 31U) * inv) >> 3U) << 11U |
                    (((((src >> 5U) & 63U) * alpha + ((dst >> 5U) & 63U) * inv) >> 3U) << 5U) |
                    (((src & 31U) * alpha + (dst & 31U) * inv) >> 3U));
            }
        }
    };
    // FUN_004201b0 passes the destroyed car's +0xb68 render
    // position into the fireball effect. The stationary QA
    // target keeps that pose during its respawn timer. Other
    // participants, moving targets and visibility remain open.
    if (drive.qa_target_view && !drive.qa_target_view->car_active &&
        drive.qa_target_view->respawn_timer > 0 && art.fire_sprite_bank) {
        const auto age = 120 - drive.qa_target_view->respawn_timer;
        const auto frame =
            render::destruction_fireball_frame_index(age, art.fire_sprite_bank->frames.size());
        if (frame)
            composite_bm15_sprite(
                *art.fire_sprite_bank, *frame,
                static_cast<float>(drive.qa_target_view->pos_x -
                                   drive.qa_target_view->forward_x * drive.camera_center),
                static_cast<float>(drive.qa_target_view->pos_y -
                                   drive.qa_target_view->forward_y * drive.camera_center),
                static_cast<float>(drive.qa_target_view->pos_z -
                                   drive.qa_target_view->forward_z * drive.camera_center));
    }
    for (const auto &item : visuals.refill_items) {
        const formats::Bm15SpriteBank *bank = nullptr;
        if (item.definition == 9U && art.armor_sprite_bank)
            bank = &*art.armor_sprite_bank;
        else if (item.definition == 10U && art.refill_sprite_bank)
            bank = &*art.refill_sprite_bank;
        if (!bank) continue;
        const auto &p = item.placement.position;
        composite_bm15_sprite(*bank, 0U, p.x, p.y, p.z + (item.definition == 10U ? 0.01F : 0.0F));
    }
}

} // namespace mcr::app::race

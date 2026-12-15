#include "fun.hpp"

#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_laser_impact_effects.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <optional>
#include <utility>

namespace mcr::app::drive {

void FunRace::publish_effects(const simulation::VehicleFleet *versus) {
    if (qa_participants && race.callbacks.on_fun_qa_target)
        race.callbacks.on_fun_qa_target(qa_participants->car(0));
    const auto participant = [&](std::uint8_t id) {
        std::pair<const simulation::OriginalVehicleState *,
                  const simulation::OriginalVehicleParameters *>
            found{nullptr, nullptr};
        if (id == kLocalParticipant) found = {&race.state, &race.context.parameters};
        if (versus && id < versus->size()) found = {&versus->car(id), &versus->parameters(id)};
        if (qa_participants)
            for (std::size_t i = 0; i < qa_participants->size(); ++i)
                if (qa_participants->participant(i) == id)
                    found = {&qa_participants->car(i), &qa_participants->params(i)};
        if (extra_front)
            for (std::size_t i = 0; i < extra_front->size(); ++i)
                if (extra_front->spec(i).id == id)
                    found = {&extra_front->car(i), &extra_front->spec(i).params};
        return found;
    };
    const auto attached_point =
        [&](std::uint8_t id,
            const std::array<float, 3> &local) -> std::optional<std::array<float, 3>> {
        const auto [car, params] = participant(id);
        if (!car || !params || !params->model_contact_anchors) return std::nullopt;
        const auto *previous = versus && id < versus->size() ? &versus->render_anchor(id) : nullptr;
        return simulation::original_attached_effect_position(
            *car, params->model_contact_anchors->center_offset, local, previous);
    };
    if (race.callbacks.on_fun_laser_impacts) {
        std::vector<simulation::FunLaserImpactVisual> visuals;
        for (const auto &effect : race.laser_impacts.effects()) {
            const auto &p = effect.local;
            if (const auto point = attached_point(effect.victim, {p.x, p.y, p.z}))
                visuals.push_back({*point, effect.frame, effect.layer});
        }
        race.callbacks.on_fun_laser_impacts(visuals);
    }
    if (race.callbacks.on_fun_emp_impacts) {
        race.emp_impacts.remove_inactive_emp([&](std::uint8_t id) {
            const auto [car, params] = participant(id);
            (void)params;
            return car && car->emp.mask != 0U;
        });
        std::vector<simulation::FunEmpImpactVisual> visuals;
        for (const auto &effect : race.emp_impacts.effects()) {
            const auto &p = effect.position;
            std::array<float, 3U> point{p.x, p.y, p.z};
            if (effect.attached) {
                const auto world = attached_point(effect.victim, point);
                if (!world) continue;
                point = *world;
            }
            visuals.push_back({point, effect.effect_id, effect.frame, effect.layer});
        }
        // Accepted-hit effects of other IDs share the EMP visual path.
        for (const auto &effect : versus ? versus->impacts() : race.projectile_impacts.effects()) {
            const auto &p = effect.position;
            std::array<float, 3U> point{p.x, p.y, p.z};
            if (effect.attached) {
                const auto world = attached_point(effect.victim, point);
                if (!world) continue;
                point = *world;
            }
            visuals.push_back(
                {point, effect.slot, effect.frame, effect.layer, effect.biased_depth});
        }
        race.callbacks.on_fun_emp_impacts(visuals);
    }
}

} // namespace mcr::app::drive

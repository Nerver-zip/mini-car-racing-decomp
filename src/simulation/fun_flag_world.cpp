#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/original_object_contact.hpp"

#include <cmath>
#include <utility>

namespace mcr::simulation {

FunFlagWorld::FunFlagWorld(std::vector<FunObjectiveCandidate> candidates,
                           std::optional<FunCaptureLine> capture_line,
                           std::uint32_t random_seed)
    : candidates_(std::move(candidates)), capture_line_(capture_line),
      initial_seed_(random_seed), rng_state_(random_seed) {}

void FunFlagWorld::release_flag_slot() noexcept {
    if (object_clock_ && flag_slot_)
        object_clock_->release(flag_slot_->slot, flag_slot_->order);
    flag_slot_.reset();
}

void FunFlagWorld::use_shared_object_clock(FunObjectClock* clock) noexcept {
    release_flag_slot();
    object_clock_ = clock;
}

void FunFlagWorld::reset() noexcept {
    release_flag_slot();
    allocation_evicted_ = false;
    if (!shared_rng_) rng_state_ = initial_seed_;
    ground_flag_.reset();
    pending_contact_.reset();
    collected_by_.reset();
    collected_in_pass_ = false;
    pending_from_pass_ = false;
    pass_evaluated_ = false;
    probes_.clear();
    update_staged_ = false;
    loss_requested_ = false;
    placement_failed_ = false;
}

bool FunFlagWorld::pass_open(const FunModeSession& session) const noexcept {
    return !session.finished() && session.mode() != FunMode::deathmatch && !session.carrier() &&
           !pending_contact_ && ground_flag_.has_value();
}

bool FunFlagWorld::pass_contact(const FunModeSession& session, std::size_t participant,
                                const OriginalVehicleState& car, const OriginalVehicleParameters& params) {
    if (!pass_open(session) || participant >= session.participant_count()) return false;
    const auto& p = ground_flag_->position;
    // 0.05F: definition 11 dispatch-row radius (FUN_0040f060 row +0x10; MCR-13 section 23).
    if (!original_object_contact(car, params, p.x, p.y, p.z, 0.05F)) return false;
    pending_contact_ = participant;
    pending_from_pass_ = true;
    release_flag_slot();
    ground_flag_.reset();
    return true;
}

void FunFlagWorld::reset_probe_history() noexcept {
    for (auto& probes : probes_) probes.valid = false;
}

bool FunFlagWorld::place(std::span<const FunFlagVehicle> vehicles) {
    if (candidates_.empty()) { placement_failed_ = true; return false; }
    std::optional<FunObjectiveCandidate> selected;
    for (int attempt = 0; attempt < 20; ++attempt) {
        const auto index = fun_objective_candidate_index(
            observer_.draw(PickupDraw::objective, shared_rng_ ? *shared_rng_ : rng_state_), candidates_.size());
        // The original may index one past the list when rand() == 32767.
        // Skip that unsafe draw; do not read outside native storage.
        if (!index) continue;
        selected = candidates_[*index];
        bool nearby = false;
        for (const auto& vehicle : vehicles) {
            if (!vehicle.state) continue;
            const auto& car = *vehicle.state;
            const double dx = selected->position.x - static_cast<float>(car.pos_x);
            const double dy = selected->position.y - static_cast<float>(car.pos_y);
            const double dz = selected->position.z - static_cast<float>(car.pos_z);
            // 0x40d7c0: the 2-unit XY test only applies within 0.15 Z.
            if (std::abs(dz) <= 0.15 && dx * dx + dy * dy <= 4.0) {
                nearby = true;
                break;
            }
        }
        if (!nearby) break;
    }
    if (selected && object_clock_) {
        const auto& p = selected->position;
        const auto slot = object_clock_->allocate({11U, p.x, p.y, p.z, 0x40000000});
        if (!slot) selected.reset();
        else {
            flag_slot_ = *slot;
            allocation_evicted_ |= slot->evicted;
        }
    }
    ground_flag_ = selected;
    placement_failed_ = !selected.has_value();
    return ground_flag_.has_value();
}

void FunFlagWorld::stage_update(FunModeSession& session, std::span<const FunFlagVehicle> vehicles) {
    const bool contact_evaluated_by_pass = pass_evaluated_;
    pass_evaluated_ = false;
    if (session.finished() || session.mode() == FunMode::deathmatch) return;
    if (update_staged_) return;
    update_staged_ = true;
    probes_.resize(vehicles.size());
    for (std::size_t i = 0; i < vehicles.size(); ++i) {
        if (!vehicles[i].state || !vehicles[i].state->car_active) {
            probes_[i].valid = false;
            continue;
        }
        const auto& car = *vehicles[i].state;
        const float half = vehicles[i].probe_half_extent;
        const float cx = std::cos(static_cast<float>(car.pitch)) * std::cos(static_cast<float>(car.yaw));
        const float cy = std::cos(static_cast<float>(car.pitch)) * std::sin(static_cast<float>(car.yaw));
        const float x = static_cast<float>(car.pos_x), y = static_cast<float>(car.pos_y);
        const std::array<CoursePoint2D, 2> current{{{x + half * cx, y + half * cy},
                                                    {x - half * cx, y - half * cy}}};
        probes_[i].previous = probes_[i].valid ? probes_[i].current : current;
        probes_[i].current = current;
        probes_[i].valid = true;
    }
    if (!contact_evaluated_by_pass) stage_contact(session, vehicles);
}

void FunFlagWorld::stage_contact(FunModeSession& session, std::span<const FunFlagVehicle> vehicles) {
    if (!session.carrier() && !pending_contact_ && ground_flag_) {
        for (std::size_t i = 0; i < vehicles.size() && i < session.participant_count(); ++i) {
            if (!vehicles[i].state || !vehicles[i].params) continue;
            const auto& p = ground_flag_->position;
            if (original_object_contact(*vehicles[i].state, *vehicles[i].params,
                                        p.x, p.y, p.z, 0.05F)) {
                pending_contact_ = i;
                release_flag_slot();
                ground_flag_.reset();
                break;
            }
        }
    }
}

void FunFlagWorld::update(FunModeSession& session, std::span<const FunFlagVehicle> vehicles) {
    collected_by_.reset();
    collected_in_pass_ = false;
    allocation_evicted_ = false;
    if (session.finished() || session.mode() == FunMode::deathmatch) return;
    if (!update_staged_) stage_update(session, vehicles);
    update_staged_ = false;
    if (!session.carrier() && !ground_flag_ && !pending_contact_ && !place(vehicles)) return;
    // An initial placement can contact a vehicle during this update too.
    if (!pending_contact_ && !session.carrier() && ground_flag_) stage_contact(session, vehicles);
    if (pending_contact_) {
        session.flag_acquired(*pending_contact_);
        collected_by_ = pending_contact_;
        collected_in_pass_ = pending_from_pass_;
        pending_from_pass_ = false;
        pending_contact_.reset();
    }
    const auto carrier = session.carrier();
    if (carrier && session.mode() == FunMode::capture_flag && capture_line_ &&
        *carrier < probes_.size() && probes_[*carrier].valid) {
        const auto& probe = probes_[*carrier];
        for (std::size_t i = 0; i < 2; ++i) {
            if (course_segment_crossing(capture_line_->start, capture_line_->end,
                                        probe.previous[i], probe.current[i])) {
                session.flag_captured(*carrier);
                (void)place(vehicles);
                return;
            }
        }
    }
    if (carrier && loss_requested_) {
        session.flag_lost_after_carrier_update();
        loss_requested_ = false;
        ground_flag_.reset();
        (void)place(vehicles);
        return;
    }
    // The original effect pass runs after the coordinator's loss check and
    // requests loss for a destroyed carrier on the following update.
    if (carrier && (*carrier >= vehicles.size() || !vehicles[*carrier].state ||
                    !vehicles[*carrier].state->car_active))
        loss_requested_ = true;
}

} // namespace mcr::simulation

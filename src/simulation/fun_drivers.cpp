#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/float_environment.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace mcr::simulation {

FunDrivers::FunDrivers(const CourseCollisionWorld &world, std::span<const RaceDriverSetup> grid,
                       FunModeSessionConfig config, std::optional<FunFlagWorld> flags,
                       std::uint32_t gameplay_rng, FunCosmeticRng *cosmetics)
    : VehicleFleet(world, grid, cosmetics), session_(config), gameplay_rng_(gameplay_rng),
      flags_(std::move(flags)) {
    if (config.participants != size() ||
        flags_.has_value() != (config.mode != FunMode::deathmatch) ||
        (config.mode == FunMode::capture_flag && !flags_->has_capture_line()))
        throw std::invalid_argument("invalid Fun world or participant count");
    for (std::size_t i = 0; i < size(); ++i) {
        if (computers_[i] || grid[i].controller)
            throw std::invalid_argument("Fun requires human drivers");
        lifecycle_.emplace_back(cars_[i], world_);
        ranks_[i] = static_cast<std::uint8_t>(i);
        probes_.push_back({&cars_[i], &parameters_[i], half_extents_[i]});
        updates_[i].poll = ControlPoll::delivered;
    }
    if (flags_) {
        flags_->use_shared_rng(gameplay_rng_);
        flags_->use_shared_object_clock(&rear_.object_clock());
    }
    const auto at = positions();
    pickups_.initialize_original(std::span(at).first(size()), gameplay_rng_,
                                 config.mode == FunMode::keep_flag);
    place_course_objects();
}

void FunDrivers::resume_from(const FunDrivers &other) {
    if (other.size() != size())
        throw std::invalid_argument("mismatched race to resume");
    *this = other;
    adopt_streams(other);
}

void FunDrivers::begin(std::size_t i, const RaceRequest &request) {
    auto &update = updates_[i];
    auto &car = cars_[i];
    update.input = request.input;
    if (!request.network || request.source || request.clear_contact ||
        (update.input.buttons & ~31U) || !(std::abs(update.input.steering) <= 1.0F) ||
        !(std::abs(update.input.throttle) <= 1.0F))
        throw std::invalid_argument("invalid Fun control source");
    if (tick_ < 0) {
        advance_fun_damage_clock(car);
        return;
    }
    // The network loop checks the limit after 0x4201b0 returns
    // (0x41f868 -> 0x42147e / 0x4214d4). The FIRST runout motion
    // already consumes +0xad3 even though the expiry sample did not.
    if (session_.finished())
        car.finish_lock = true;
    if (tick_ % 4 == 0 && !retired_[i]) {
        if (request.retire) {
            if (car.car_active) {
                (void)apply_fun_projectile_damage(car, inventory_[i], 1'000'000);
                record_fun_damage_penalty(car, -1, i);
            }
            retired_[i] = true;
        } else if (!request.retain_controls) {
            latch_original_vehicle_controls(car, update.input);
        }
    }
    const bool active = car.car_active;
    update.motion =
        lifecycle_[i].pre_step(car, !retired_[i]) ? FunMotion::drive : FunMotion::inactive;
    if (!active && car.car_active)
        attribution_.clear(i);
}

void FunDrivers::end(std::size_t i) {
    auto &car = cars_[i];
    if (updates_[i].motion == FunMotion::inactive)
        ++car.tick;
    const bool active = car.car_active;
    lifecycle_[i].post_step(car, &inventory_[i].special_remaining);
    if (active && !car.car_active) {
        emit_fun_destruction(car, render_anchors_[i], tick_, cosmetics_->state(), impacts_,
                             debris_[i]);
        // +0xa0c after the object pass includes the last accepted hit and
        // barrier attribution. A blocked hit cannot take the credit.
        if (!retired_[i]) {
            const auto cause = static_cast<std::size_t>(car.fun_last_damage_source);
            if (cause < size())
                attribution_.observe_attacker(i, cause);
            else
                attribution_.clear(i);
            attribution_.finalize_destruction(i, car, session_, !car.finish_lock);
        }
        emit_single_cue(&cues_, audio::CombatCue::destruction, tick_,
                        std::array{float(car.pos_x), float(car.pos_y)});
    }
}

void FunDrivers::publish_ranks() {
    // 0x4206fb..756 collects the keys in PREVIOUS rank order before
    // 0x42077e handles flags. 0x420a10..36 exchanges each strictly
    // better pair. A third driver can therefore reverse an equal pair.
    // 0x421320 copies the rank to place after each locked update.
    places_ = ranks_;
    std::array<std::uint8_t, 8> order{};
    for (std::size_t i = 0; i < size(); ++i)
        order[ranks_[i]] = static_cast<std::uint8_t>(i);
    for (std::size_t i = 0; i < size(); ++i) {
        for (std::size_t j = i + 1; j < size(); ++j) {
            if (session_.score(order[j]) > session_.score(order[i]))
                std::swap(order[i], order[j]);
        }
        ranks_[order[i]] = static_cast<std::uint8_t>(i);
    }
}

FunVehicleCollisionReport FunDrivers::step(std::span<const RaceRequest> requests,
                                           SkidMarkPool *marks, OriginalSmokePool *smoke,
                                           const SkidEmitter &emit_skid) {
    const SimulationFloatEnvironment environment;
    if (requests.size() != size())
        throw std::invalid_argument("missing Fun driver request");
    if (ready_for_results())
        throw std::logic_error("Fun match is over");
    course_objects_.apply(world_, rear_.object_clock());
    for (std::size_t i = 0; i < size(); ++i)
        begin(i, requests[i]);
    auto contacts = move_and_interact(smoke, &session_, flags_ ? &*flags_ : nullptr);
    if (tick_ < 0) {
        for (auto &car : cars_)
            car.tick = 0;
        publish_ranks();
        // The first LNP3 frame already includes the objective draw.
        if (flags_)
            flags_->update(session_, probes_);
    } else {
        if (flags_)
            flags_->stage_update(session_, probes_);
        for (std::size_t i = 0; i < size(); ++i)
            end(i);
        publish_ranks();
        const auto at = positions();
        const auto spawned =
            pickups_.replace(std::span(at).first(size()), collected_, gameplay_rng_);
        emit_refill_cues(&cues_, {}, spawned, tick_);
        if (flags_)
            flags_->update(session_, probes_);
        session_.tick(
            std::all_of(retired_.begin(), retired_.begin() + size(), [](bool b) { return b; }));
        score_events_ = session_.take_score_events();
    }
    if (flags_) {
        // The ordered contact pass already supplied its own pickup cue.
        if (flags_->flag_collected_by() && !flags_->flag_collected_in_pass())
            emit_single_cue(&cues_, audio::CombatCue::flag_pickup, std::max(tick_, 0));
        // 0x420989..b4 -> 0x40ed70. Retain the last valid float
        // position if the carrier is inactive or has no course face.
        if (const auto owner = session_.carrier()) {
            const auto &car = cars_.at(*owner);
            if (car.car_active && car.face_id >= 0)
                flag_position_ = {float(car.pos_x), float(car.pos_y), float(car.pos_z)};
        } else if (const auto &flag = flags_->ground_flag()) {
            flag_position_ = flag->position;
        }
    }
    advance_effects(marks, smoke, emit_skid);
    ++tick_;
    return contacts;
}

int FunDrivers::countdown_stage() const noexcept {
    if (tick_ >= 1200)
        return -1;
    return tick_ >= 480 ? 4 : session_.countdown_stage();
}

} // namespace mcr::simulation

#include "../fun/combat_test_model.hpp"
#include "check.hpp"
#include "mcr/lan/checkpoint.hpp"

#include <array>
#include <stdexcept>

namespace {
using namespace mcr::simulation;
using namespace mcr::lan;

CourseCollisionWorld flat() {
    CourseTriangleFace a{}, b{};
    a.vertices = {0, 3, 2};
    a.neighbors = {0, 0, 1};
    b.vertices = {0, 2, 1};
    b.face_id = 1;
    return CourseCollisionWorld::from_triangles({{-5, -5, 0}, {5, -5, 0}, {5, 5, 0}, {-5, 5, 0}},
                                                {a, b}, 5);
}

auto grid() {
    std::array<RaceDriverSetup, 2> grid{};
    std::array<std::byte, 64> encoded{};
    auto mesh = combat_test::make_combat_test_model(encoded);
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto &d = grid[i];
        d.car.pos_x = i ? 0.0 : 2.0;
        d.car.pos_y = 3.0;
        d.car.forward_x = 1;
        d.car.forward_y = 0;
        d.car.yaw = 0;
        d.car.face_id = 0;
        d.parameters = OriginalVehicleParameters::from_model_index(2);
        REQUIRE(apply_original_model_collision_ellipse(d.parameters, mesh));
        d.collision = {{-.045F, .045F, -.1F, .1F}, 2.25F};
        d.route.probe_half_extent = .09F;
        d.car.current_health = d.car.max_health = d.parameters.max_health;
    }
    return grid;
}

struct Match {
    std::array<RaceRequest, 2> inputs{};
    FunDrivers arena;
    Match(FunMode mode, FunLimitKind kind, std::span<const RaceDriverSetup> drivers,
          std::optional<FunFlagWorld> flag = std::nullopt)
        : arena(flat(), drivers, {mode, kind, 1, drivers.size()}, std::move(flag), 42) {
        for (auto &request : inputs)
            request.network = true;
        step();
        REQUIRE(arena.tick() == 0);
    }
    Digest step() {
        const auto contacts = arena.step(inputs);
        arena.publish_render_anchors();
        Checkpoint check;
        check.arena(arena);
        check.contacts(contacts);
        return check.digest();
    }
    void until(int tick) {
        while (arena.tick() < tick)
            step();
    }
};

void retained_controls() {
    Match m(FunMode::deathmatch, FunLimitKind::minutes, grid());
    m.until(400);
    m.inputs[0].input = controls(command_from_mask(1));
    m.until(404);
    m.inputs[0].input = {};
    m.inputs[0].retain_controls = true;
    m.until(408);
    REQUIRE(m.arena.car(0).ctrl_throttle_target == 1.0F);
    m.inputs[0].retain_controls = false;
    m.step();
    REQUIRE(m.arena.car(0).ctrl_throttle_target == 0.0F);
}

void time_limit() {
    Match a(FunMode::deathmatch, FunLimitKind::minutes, grid());
    Match b(FunMode::deathmatch, FunLimitKind::minutes, grid());
    const auto &s = a.arena.session();
    for (int tick = 0; tick < 8159; ++tick) {
        REQUIRE(!a.arena.ready_for_results());
        if (tick == 7520)
            a.inputs[0].input = b.inputs[0].input = controls(command_from_mask(1));
        REQUIRE(a.step() == b.step());
        if (tick == 359)
            REQUIRE(a.arena.countdown_stage() == 3);
        if (tick == 479)
            REQUIRE(a.arena.countdown_stage() == 4);
        if (tick == 1199)
            REQUIRE(a.arena.countdown_stage() == -1);
        if (tick == 7558)
            REQUIRE(!s.finished() && s.remaining_ticks() == 0);
        if (tick == 7559) {
            REQUIRE(s.finished() && !a.arena.car(0).finish_lock);
            REQUIRE(a.arena.car(0).ctrl_throttle > 0);
        }
        if (tick == 7560) {
            REQUIRE(s.finish_runout_remaining() == 599 && a.arena.car(1).finish_lock);
            REQUIRE(a.arena.car(0).ctrl_throttle == 0);
        }
    }
    REQUIRE(a.arena.ready_for_results());
    REQUIRE(s.standings()[1].participant == 1);
}

void fire(FunLimitKind kind) {
    auto drivers = grid();
    drivers[0].car.current_health = 0;
    drivers[1].front_ids[0] = 0;
    drivers[1].inventory.front[0] = {1, 20, 20};
    Match match(FunMode::deathmatch, kind, drivers);
    match.until(400);
    match.inputs[1].input = controls(command_from_mask(16));
    const auto &session = match.arena.session();
    for (int i = 0; i < 90 && match.arena.car(0).car_active; ++i)
        match.step();
    REQUIRE(!match.arena.car(0).car_active);
    REQUIRE(session.score(1) == 1 && session.score(0) == 0);
    REQUIRE(session.combat_result(1, 0) == 1 && session.combat_result(0, 1) == 0);
    REQUIRE(session.standings()[0].participant == 1);
    REQUIRE(session.finished() == (kind == FunLimitKind::score));
    match.inputs[1].input = {};
    const auto hit = match.arena.tick();
    match.until(hit + 119);
    REQUIRE(!match.arena.car(0).car_active);
    match.step();
    REQUIRE(match.arena.car(0).car_active && match.arena.car(0).current_health > 0);
    REQUIRE(session.score(1) == 1);
}

void flags(FunMode mode) {
    auto drivers = grid();
    FunObjectiveCandidate point{0, 0, 0, {0, 3, 0}, 0};
    Match m(mode, FunLimitKind::score, drivers,
            FunFlagWorld({point}, FunCaptureLine{{.5F, 2.F}, {.5F, 4.F}}, 42));
    REQUIRE(m.arena.cues().size() == 1);
    REQUIRE(m.arena.cues()[0].cue == mcr::audio::CombatCue::flag_pickup);
    m.step();
    REQUIRE(m.arena.cues().empty());
    const auto &session = m.arena.session();
    REQUIRE(session.carrier() == 1);
    const auto position = m.arena.flag_position();
    REQUIRE(position.x == float(m.arena.car(1).pos_x));
    REQUIRE(position.y == float(m.arena.car(1).pos_y));
    REQUIRE(position.z == float(m.arena.car(1).pos_z));
    m.until(400);
    if (mode == FunMode::capture_flag) {
        m.inputs[1].input = controls(command_from_mask(1));
        while (!session.finished() && m.arena.tick() < 660)
            m.step();
        REQUIRE(!session.carrier());
        REQUIRE(session.score(1) == 1);
    } else {
        REQUIRE(session.score(1) == 2 && session.score_limit() == 10);
        m.until(2169);
        REQUIRE(session.score(1) == 10);
    }
    REQUIRE(session.finished());
    // Flag scoring follows rank sampling. The score lock subsequently
    // copies the last published rank, including on every runout tick.
    const auto before = mode == FunMode::capture_flag ? 1U : 0U;
    REQUIRE(!m.arena.place(1) && m.arena.rank(1) == before);
    REQUIRE(m.arena.standings().at(before).participant == 1);
    m.step();
    REQUIRE(m.arena.rank(1) == 0 && m.arena.place(1) == before);
    m.step();
    REQUIRE(m.arena.place(1) == 0 && m.arena.standings().front().participant == 1);
}

// The two drivers simultaneously enter the contact radius. Exercise the
// same ordered pool pass as the fleet, including the case where the first
// row is inactive. Each one-use item must be attributed exactly once.
void contested_pickups(bool first_active) {
    auto drivers = grid();
    const auto world = flat();
    FunRearMineWorld manager(world.world_half_extent());
    FunRefillWorld items(world, &manager.object_clock());
    FunModeSession session({FunMode::capture_flag, FunLimitKind::minutes, 1, 2});
    FunFlagWorld flags({FunObjectiveCandidate{0, 0, 0, {0, 3, 0}, 0}},
                       FunCaptureLine{{2.F, 2.F}, {2.F, 4.F}}, 42);
    flags.use_shared_object_clock(&manager.object_clock());
    flags.update(session, {});
    const FunRefillPlacement point{{0, 3, 0}, 0, 0};
    items.probe_set_objects({{point, 9}, {point, 10}});
    std::vector<RearContactTarget> targets;
    std::vector<FunFlagVehicle> probes;
    for (std::uint8_t i = 0; i < drivers.size(); ++i) {
        auto &d = drivers[i];
        d.car.pos_x = i ? -.05 : .05;
        d.car.car_active = i || first_active;
        d.car.current_health = 1;
        d.inventory.front[0] = {2, 10, 0};
        targets.push_back({i, d.car, d.parameters, d.inventory});
        probes.push_back({&d.car, &d.parameters, .09F});
    }
    const std::uint8_t winner = first_active ? 0 : 1;
    FunRefillWorld::Collected collected;
    FunRearMineWorld::Update events;
    manager.contact_pass(targets, events, &items, &collected, &flags, &session);
    flags.update(session, probes);
    REQUIRE(session.carrier() == winner && !flags.ground_flag());
    REQUIRE(collected.armor == 1 && collected.ammo == 1 && items.objects().empty());
    REQUIRE(collected.participants == std::vector<std::uint8_t>(2, winner));
    REQUIRE(drivers[winner].inventory.front[0].remaining == 20);
    REQUIRE(drivers[winner].car.current_health == drivers[winner].car.max_health);
    REQUIRE(drivers[1 - winner].inventory.front[0].remaining == 0);
    REQUIRE(drivers[1 - winner].car.current_health == 1);
    manager.contact_pass(targets, events, &items, &collected, &flags, &session);
    REQUIRE(collected.total() == 2);
}

void change_carrier() {
    auto drivers = grid();
    drivers[0].car.pos_x = -2;
    const FunObjectiveCandidate point{0, 0, 0, {0, 3, 0}, 0};
    Match match(FunMode::keep_flag, FunLimitKind::minutes, drivers,
                FunFlagWorld({point}, std::nullopt, 42));
    match.until(400);
    const auto &session = match.arena.session();
    REQUIRE(session.carrier() == 1 && session.score(1) == 2);
    match.inputs[1].retire = true;
    match.step();
    REQUIRE(!match.arena.car(1).car_active && session.carrier() == 1);
    match.step();
    REQUIRE(!session.carrier() && match.arena.flags()->ground_flag());
    match.inputs[0].input = controls(command_from_mask(1));
    while (!session.carrier() && match.arena.tick() < 850)
        match.step();
    REQUIRE(session.carrier() == 0 && session.score(0) == 1);
    REQUIRE(match.arena.retired(1) && session.score(1) == 2);
    REQUIRE(match.arena.flag_position().x == float(match.arena.car(0).pos_x));
    const int now = match.arena.tick();
    // Brake after the pickup, before the edge of the 10-unit test floor.
    match.inputs[0].input = controls(command_from_mask(2));
    while (match.arena.car(0).vel_x > .5 && match.arena.tick() < now + 120)
        match.step();
    match.inputs[0].input = {};
    match.until(now + 241);
    REQUIRE(session.carrier() == 0);
    REQUIRE(session.score(0) == 2 && session.score(1) == 2);
}

void empty_triggers() {
    auto drivers = grid();
    drivers[1].front_ids[0] = 0;
    drivers[1].rear_id = 0;
    Match match(FunMode::deathmatch, FunLimitKind::minutes, drivers);
    match.until(400);
    match.inputs[1].input = controls(command_from_mask(16 | 256));
    match.step();
    const auto events = match.arena.cues();
    REQUIRE(events.size() == 2);
    for (const auto &event : events) {
        REQUIRE(event.cue == mcr::audio::CombatCue::empty_weapon);
        REQUIRE(event.source_participant == 1 && event.has_position);
    }
    match.step();
    REQUIRE(match.arena.cues().empty());
}

void banners() {
    for (const auto mode : {FunMode::deathmatch, FunMode::capture_flag, FunMode::keep_flag}) {
        VersusPickupEvent event;
        event.collect(mode);
        REQUIRE(event.count == 0 && event.combo == 1 && event.timer == 180);
        event.timer = 1;
        event.collect(mode);
        REQUIRE(event.count == 0 && event.timer == 180);
        REQUIRE(event.combo == (mode == FunMode::deathmatch ? 2 : 1));
        event.timer = 0;
        event.collect(mode);
        REQUIRE(event.combo == 1);
    }
}

void surrender() {
    Match m(FunMode::deathmatch, FunLimitKind::score, grid());
    m.inputs[1].retire = true;
    m.until(165);
    REQUIRE(!m.arena.car(1).car_active && m.arena.retired(1));
    REQUIRE(!m.arena.session().finished() && !m.arena.retired(0));
    m.inputs[0].retire = true;
    m.until(169);
    REQUIRE(m.arena.session().finished());
    for (auto row : m.arena.session().standings())
        REQUIRE(!row.score && !row.eliminations && !row.self_destructions);
}
} // namespace
int main() {
    fire(FunLimitKind::score);
    fire(FunLimitKind::minutes);
    flags(FunMode::keep_flag);
    flags(FunMode::capture_flag);
    contested_pickups(true);
    contested_pickups(false);
    change_carrier();
    empty_triggers();
    banners();
    surrender();
    retained_controls();
    time_limit();
}

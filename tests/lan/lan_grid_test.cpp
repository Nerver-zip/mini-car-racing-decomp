#include "navigation_checks.hpp"

#include "mcr/app/race_session.hpp"
#include "mcr/lan/checkpoint.hpp"

#include <algorithm>
#include <iostream>
#include <utility>

namespace {
using namespace mcr;
using namespace mcr::app;
using namespace mcr::simulation;
using namespace mcr::lan;

CourseCollisionWorld flat() {
    CourseTriangleFace a{}, b{};
    a.vertices = {0, 3, 2};
    a.neighbors = {0, 0, 1};
    b.vertices = {0, 2, 1};
    b.face_id = 1;
    return CourseCollisionWorld::from_triangles(
        {{-16, -16, 0}, {16, -16, 0}, {16, 16, 0}, {-16, 16, 0}}, {a, b}, 16);
}

struct Grid {
    std::array<RaceDriverSetup, 3> setup;
    std::array<RaceRequest, 3> inputs{};
    RaceDrivers race;
    Grid() : setup{}, race(flat(), init()) {
        (void)race.step(inputs); // coordinator -1
        race.publish_render_anchors();
    }

    std::span<RaceDriverSetup> init() {
        for (unsigned i = 0; i < setup.size(); ++i) {
            auto &d = setup[i];
            d.car.pos_x = -.14 + .14 * i;
            d.car.pos_y = .03 * i;
            d.car.face_id = 0;
            d.parameters = OriginalVehicleParameters::from_model_index(2);
            d.collision = {{-.045F, .045F, -.1F, .1F}, 2.25F};
            d.route.laps = 4;
            d.route.start_stage = 3;
        }
        return setup;
    }

    std::array<Digest, ticks_per_input> step(const Bundle &bundle) {
        REQUIRE(bundle.input.tick == static_cast<std::uint32_t>(race.tick()));
        std::array<Digest, ticks_per_input> hashes{};
        for (std::size_t i = 0; i < inputs.size(); ++i) {
            inputs[i].network = true;
            inputs[i].input = controls(bundle.input.commands[i]);
            inputs[i].retire = bundle.surrendered & (1U << i);
        }
        for (auto &hash : hashes) {
            const auto contacts = race.step(inputs);
            race.publish_render_anchors();
            Checkpoint check;
            check.circuit(race);
            check.contacts(contacts);
            hash = check.digest();
        }
        return hashes;
    }

    void settle(FrontendRaceRecord &record) {
        REQUIRE(race.results().race_finished());
        auto &v = *record.versus;
        for (const auto &[standing, award] : race.settle_versus(v.roster, v.starts))
            record.circuit_finish.push_back({standing.participant, award, {}});
    }
};

void mixed_setup() {
    test::Window host(true, nullptr), guest(false, nullptr);
    auto &h = host.session;
    auto &g = guest.session;
    auto sync = [&] {
        host.accept(guest);
        guest.accept(host);
    };
    sync();
    REQUIRE(h.choose(Mode::versus));
    sync();
    REQUIRE(g.act({Op::ready}));
    sync();
    REQUIRE(h.options() && h.configure({Mode::versus, 2, 4, 5, 55}) && h.shop());
    sync();
    RaceSession a, b;
    a.begin_network(h);
    b.begin_network(g);
    a.network_opponents(host.state.network_panel, {});
    const auto &rows = host.state.network_panel.rows;
    REQUIRE(rows.size() == 8);
    std::array<bool, frontend_emblem_count> used{};
    for (std::size_t i = 0; i < rows.size(); ++i) {
        REQUIRE(!std::exchange(used.at(rows[i].emblem), true));
        if (i < 3)
            REQUIRE(rows[i].driver == i + 1);
        else
            REQUIRE(!rows[i].kick && !rows[i].local && !rows[i].surrender &&
                    rows[i].name == "CPU " + std::to_string(i));
    }
    REQUIRE(h.act({Op::buy_car, 1, 0}) && h.act({Op::buy_car, 2, 1}));
    REQUIRE(g.act({Op::buy_car, 3, 1}));
    sync();
    REQUIRE(h.act({Op::start}) && g.act({Op::start}));
    sync();
    REQUIRE(h.course(1) && h.launch());
    sync();
    auto first = a.prepare_network(host.state, h, host.menu);
    auto second = b.prepare_network(guest.state, g, guest.menu);
    REQUIRE(first.course == 1 && first.record.versus->roster.computers.size() == 5);
    const auto good = network_setup_digest(first.record);
    REQUIRE(good == network_setup_digest(second.record));
    auto changed = second.record;
    ++changed.versus->objects_rng;
    REQUIRE(network_setup_digest(changed) != good);
    changed = second.record;
    changed.versus->roster.computers.back().credits++;
    REQUIRE(network_setup_digest(changed) != good);
    changed = second.record;
    std::swap(changed.versus->starts.slots[1], changed.versus->starts.slots[6]);
    REQUIRE(network_setup_digest(changed) != good);
    REQUIRE(h.loaded(good) && g.loaded(network_setup_digest(second.record)));
    sync();
    REQUIRE(h.phase() == Phase::racing && g.phase() == Phase::racing);
    {
        Commands foreign{command_from_mask(1)};
        foreign[3] = command_from_mask(1);
        Commands outside{};
        outside[7] = command_from_mask(1);
        REQUIRE(!h.submit(foreign) && !g.submit(outside));
    }
}

void replay(bool corrupt) {
    test::Window host(true, nullptr), guest(false, nullptr);
    auto &h = host.session;
    auto &g = guest.session;
    auto sync = [&] {
        host.accept(guest);
        guest.accept(host);
    };
    sync();
    REQUIRE(h.choose(Mode::versus));
    sync();
    REQUIRE(g.act({Op::ready}));
    sync();
    REQUIRE(h.options() && h.configure({Mode::versus, 1, 1, 0, 45}) && h.shop());
    sync();
    RaceSession a, b;
    a.begin_network(h);
    b.begin_network(g);
    REQUIRE(h.act({Op::buy_car, 1, 0}) && h.act({Op::buy_car, 2, 1}));
    REQUIRE(g.act({Op::buy_car, 3, 0}));
    sync();
    REQUIRE(h.act({Op::start}) && g.act({Op::start}));
    sync();
    REQUIRE(h.launch());
    sync();
    auto first = a.prepare_network(host.state, h, host.menu);
    auto second = b.prepare_network(guest.state, g, guest.menu);
    REQUIRE(first.record.local_inputs[0].profile_slot == 1);
    REQUIRE(first.record.local_inputs[1].profile_slot == 2);
    REQUIRE(second.record.local_inputs[0].race_row == 2 &&
            second.record.local_inputs[0].profile_slot == 0);
    REQUIRE(championship_local_input_seat(first.record.local_inputs, 0) == 0);
    REQUIRE(championship_local_input_seat(first.record.local_inputs, 1) == 1);
    REQUIRE(!championship_local_input_seat(first.record.local_inputs, 2));
    REQUIRE(!championship_local_input_seat(second.record.local_inputs, 0));
    REQUIRE(championship_local_input_seat(second.record.local_inputs, 2) == 0);
    REQUIRE(h.loaded(network_setup_digest(first.record)));
    REQUIRE(g.loaded(network_setup_digest(second.record)));
    sync();
    Grid ha, gb;
    Hash all;
    for (unsigned tick = 0; tick < 720; tick += ticks_per_input) {
        if (tick == 120) {
            REQUIRE(h.act({Op::pause}));
            sync();
            REQUIRE(h.act({Op::surrender}));
            REQUIRE(g.act({Op::surrender}) && g.act({Op::ready}));
            sync();
            REQUIRE(h.resume());
            sync();
        }
        REQUIRE(!h.window() && !g.window());
        // Row 0 is a keyboard (digital endpoints). Rows 1 and 2 are analog
        // controllers on different peers whose partial values change at
        // every command boundary, crossing neutral and both endpoints.
        const auto analog = [&](int phase, std::uint8_t actions) {
            const int v = static_cast<int>((tick / ticks_per_input * 37 + phase) % 2049) - 1024;
            return Command{actions, false, static_cast<std::int16_t>(v),
                           static_cast<std::int16_t>(tick % 64 == 0 ? 0 : 700 - v / 4)};
        };
        Commands host_rows{command_from_mask(5), analog(300, 0)};
        Commands guest_rows{};
        guest_rows[2] = analog(1500, tick % 16 ? 0 : 1);
        REQUIRE(h.submit(host_rows) && g.submit(guest_rows));
        sync();
        REQUIRE(h.window() && g.window());
        auto other = *g.window();
        if (corrupt && tick == 32)
            other.input.commands[1].steering ^= 1; // one quantization step
        auto left = ha.step(*h.window());
        auto right = gb.step(other);
        REQUIRE(h.commit(left) && g.commit(right));
        if (corrupt && tick == 32) {
            REQUIRE(left != right);
            const auto check = g.poll();
            REQUIRE(check);
            (void)h.receive(2, check->message);
            REQUIRE(h.reason() == Reason::desync && h.stats().mismatch == 32);
            return;
        }
        REQUIRE(left == right);
        all.add(left);
        sync();
    }
    REQUIRE(h.stats().verified == 720 && !h.stats().mismatch);
    ha.settle(first.record);
    gb.settle(second.record);
    auto duplicate = first;
    const auto left = a.settle_network(host.state.post_race, std::move(first));
    const auto right = b.settle_network(guest.state.post_race, std::move(second));
    REQUIRE(left.ledger == right.ledger);
    bool refused = false;
    try {
        (void)a.settle_network(host.state.post_race, std::move(duplicate));
    } catch (const std::logic_error &) {
        refused = true;
    }
    REQUIRE(refused);
    const auto before = h.room().drivers[2].credits;
    REQUIRE(h.finish(left) && g.finish(right));
    REQUIRE(h.room().drivers[2].credits == before);
    sync();
    REQUIRE(h.room().drivers[2].credits == g.room().drivers[2].credits &&
            h.room().drivers[2].credits > before);
    REQUIRE(host.state.screen == FrontendScreen::race_results);
    REQUIRE(host.state.post_race.rows.front().participant == 2);
    REQUIRE(a.versus()->starts.slots.at(2) == 0 && b.versus()->starts.slots.at(0) == 2);
    std::cout << "ticks=720 digest=" << all.value() << " settlement=" << left.ledger << '\n';
}
} // namespace

int main() {
    mixed_setup();
    replay(true);
    replay(false);
}

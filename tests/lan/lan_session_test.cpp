#include "check.hpp"
#include "mcr/lan/session.hpp"

#include <array>
#include <string>

namespace {
// Digital key masks as protocol 3 commands, by participant row.
mcr::lan::Commands keys(std::initializer_list<std::uint16_t> masks) {
    mcr::lan::Commands result{};
    std::size_t i = 0;
    for (auto mask : masks)
        result.at(i++) = mcr::lan::command_from_mask(mask);
    return result;
}

using namespace mcr::lan;

Message transfer(Session &from, Session &to, PeerId link, PeerId target, bool accept = true) {
    const auto out = from.poll();
    REQUIRE(out && out->to == target);
    const auto bytes = encode(out->message);
    const auto m = decode(bytes);
    REQUIRE(m);
    const auto previous = to.phase();
    const auto accepted = to.receive(link, *m);
    std::cout << link << " -> " << target << " round " << m->round << " seq " << m->sequence
              << " type " << m->payload.index() + 1 << ' ' << describe(previous) << " -> "
              << describe(to.phase()) << (accepted ? " ok" : " rejected") << '\n';
    REQUIRE(accept == accepted);
    return *m;
}

struct Pair {
    Session h;
    Session g;
    Pair() {
        h.update(500);
        g.update(500);
        REQUIRE(h.host(111, 99, {{"Alpha", 8}}));
        REQUIRE(g.join(111, {{"Echo", 8}}));
        request();
        response();
        both(Phase::lobby);
        REQUIRE(g.id() == 2 && g.room().find(g.id(), 0)->identity.emblem == 9);
    }

    Message request(bool ok = true) { return transfer(g, h, 2, 1, ok); }
    Message response(bool ok = true) { return transfer(h, g, 1, 2, ok); }
    void both(Phase phase) { REQUIRE(h.phase() == phase && g.phase() == phase); }
    void action(Action a) {
        REQUIRE(g.act(a));
        request();
        response();
    }
    void shop(Mode mode = Mode::versus) {
        if (mode != Mode::championship) {
            REQUIRE(h.choose(mode));
            response();
        }
        REQUIRE(!h.options());
        action({Op::ready});
        REQUIRE(h.options());
        response();
        both(Phase::options);
        REQUIRE(!g.configure({mode}) && !g.shop() && !h.choose(Mode::capture));
        REQUIRE(h.configure({mode, 1, 1, 0, 55}));
        response();
        REQUIRE(h.shop());
        response();
        both(Phase::garage);
        REQUIRE(!h.act({Op::start}));
        REQUIRE(!h.act({Op::buy_car, 2, 0}));
        REQUIRE(!g.act({Op::buy_car, 1, 0}));
        REQUIRE(h.act({Op::buy_car, 1, 0}));
        response();
        // The guest selects a car while the host tries to revisit game type.
        const auto revision = h.room().revision;
        REQUIRE(g.act({Op::buy_car, 2, 1}));
        REQUIRE(!h.choose(mode == Mode::versus ? Mode::championship : Mode::versus));
        REQUIRE(h.room().revision == revision);
        request();
        response();
        REQUIRE(g.room().settings.mode == mode);
        REQUIRE(h.room().drivers[1].car->model == 1 && g.room().drivers[0].car->model == 0);
        if (mode != Mode::championship) {
            REQUIRE(h.room().drivers[1].credits == 60000);
            action({Op::upgrade, 2, 6});
            REQUIRE(h.room().drivers[1].credits == 55000 && h.room().drivers[1].car->motor == 1);
            action({Op::sell, 2, 6});
            REQUIRE(g.room().drivers[1].credits == 57500 && g.room().drivers[1].car->motor == 0);
        }
    }

    void load(Mode mode = Mode::versus) {
        shop(mode);
        REQUIRE(h.act({Op::start}));
        response();
        REQUIRE(h.phase() == Phase::waiting && g.phase() == Phase::garage);
        REQUIRE(!h.choose(Mode::deathmatch) && !h.launch() && !h.act({Op::buy_car, 1, 1}));
        action({Op::start});
        if (mode != Mode::championship) {
            both(Phase::course);
            REQUIRE(!g.launch() && !g.course(0) && !h.course(35));
            REQUIRE(h.course(0));
            response();
            REQUIRE(h.launch());
            response();
        }
        both(Phase::loading);
    }

    void race(Mode mode = Mode::versus) {
        load(mode);
        REQUIRE(g.loaded(777));
        request();
        REQUIRE(!g.loaded(777) && !g.submit({}) && !h.window());
        REQUIRE(h.loaded(777));
        response();
        both(Phase::racing);
    }

    Message step() {
        REQUIRE(!h.submit(keys({0, 4})) && !g.submit(keys({1, 0})));
        REQUIRE(h.submit(keys({5})));
        REQUIRE(!h.window());
        REQUIRE(g.submit(keys({0, 9})));
        auto input = request();
        response();
        for (auto *s : {&h, &g}) {
            REQUIRE(s->window() && s->window()->input.commands == keys({5, 9}));
            REQUIRE(s->window()->input.tick == 0);
            REQUIRE(s->commit({100, 101, 102, 103}));
            REQUIRE(!s->window() && !s->commit({}));
        }
        request();
        REQUIRE(h.stats().verified == 4);
        return input;
    }

    Settlement awards() {
        Settlement v{429, {}};
        for (const auto &d : h.room().drivers)
            v.humans.push_back(
                {d.id, d.credits + (d.id == 1 ? 1600 : 1400), d.id == 1 ? 1000 : 600});
        return v;
    }
};

void menu() {
    Pair p;
    REQUIRE(p.g.act({Op::ready}));
    REQUIRE(p.h.choose(Mode::versus));
    p.request(false); // late Ready
    p.response();
    REQUIRE(!p.g.room().ready());
    REQUIRE(p.g.act({Op::ready}));
    auto ready = p.request();
    REQUIRE(!p.h.receive(2, ready)); // same sequence
    p.response();
    REQUIRE(p.h.room().ready());
    REQUIRE(p.h.act({Op::emblem, 1}));
    REQUIRE(p.g.act({Op::emblem, 2}));
    p.request();
    p.response();
    p.response();
    REQUIRE(!p.h.room().ready() &&
            p.h.room().drivers[0].identity.emblem != p.g.room().drivers[1].identity.emblem);
    for (int i = 0; i < 6; ++i)
        p.action({Op::chat, 2, 0, 0, "hello " + std::to_string(i)});
    REQUIRE(p.h.room().chat.size() == 5 && p.g.room().chat.front() == "Echo> hello 1");
    REQUIRE(p.g.act({Op::emblem, 2}));
    auto out = p.g.poll();
    REQUIRE(out);
    auto &m = out->message;
    std::get<Request>(m.payload).action.driver = 1;
    const auto revision = p.h.room().revision;
    REQUIRE(!p.h.receive(2, m) && p.h.room().revision == revision);
    REQUIRE(p.h.kick(2));
    p.response();
    REQUIRE(p.g.phase() == Phase::closed && p.g.reason() == Reason::kicked);
    REQUIRE(p.h.room().drivers.size() == 1 && p.h.options());
    REQUIRE(p.h.room().chat.empty());
    p.h.leave();
    p.h.reset();
    p.g.reset();
    REQUIRE(p.h.host(222, 123, {{"Host", 1}}));
    REQUIRE(p.g.join(222, {{"Guest", 0}}));
    REQUIRE(!p.h.receive(2, m));
    p.request();
    p.response();
    p.h.leave();
    p.response();
    REQUIRE(p.g.reason() == Reason::host_quit);
}

void crossed_menu_actions() {
    for (const auto mode : {Mode::versus, Mode::championship, Mode::capture}) {
        Pair p;
        p.shop(mode);
        if (mode == Mode::championship) {
            // A second purchase exceeds the remaining balance plus trade-in.
            REQUIRE(p.g.act({Op::buy_car, 2, 0}));
            p.request(false);
            REQUIRE(p.h.room().drivers[1].car->model == 1 && p.h.room().drivers[1].credits == 1500);
        }

        // Neither computer has received the other one's command. Leaving
        // must release the host's wait without granting control of seat 2.
        p.g.leave();
        REQUIRE(p.h.act({Op::start}) && p.h.phase() == Phase::waiting);
        p.request();
        REQUIRE(!p.h.room().connected(2) && p.h.room().drivers[1].surrendered);
        if (mode != Mode::championship) {
            REQUIRE(p.h.phase() == Phase::course);
            REQUIRE(p.h.launch());
        }
        REQUIRE(p.h.loaded(6) && p.h.phase() == Phase::racing);
        REQUIRE(!p.h.submit(keys({0, 1})) && p.h.submit(keys({1})));
        REQUIRE(p.h.window() && p.h.window()->surrendered == 2);
    }
}

void pause_at_boundary() {
    for (bool host_finishes_first : {false, true}) {
        Pair p;
        p.race();
        REQUIRE(p.h.submit(keys({1})) && p.g.submit(keys({0, 9})));
        p.request();
        p.response();
        // One peer is still rendering when the host sends Pause.
        auto &fast = host_finishes_first ? p.h : p.g;
        auto &slow = host_finishes_first ? p.g : p.h;
        REQUIRE(fast.commit({1, 2, 3, 4}));
        REQUIRE(p.h.act({Op::pause}));
        p.response();
        p.both(Phase::paused);
        REQUIRE(!fast.window() && !slow.submit({}));
        REQUIRE(slow.window() && slow.window()->input.tick == 0);
        REQUIRE(slow.commit({1, 2, 3, 4}));
        p.request();
        REQUIRE(!slow.window() && p.h.stats().verified == 4);
        // A real finish in that last bundle preempts the panel.
        REQUIRE(slow.finish(p.awards()));
        REQUIRE(fast.finish(p.awards()));
        p.request();
        p.response();
        p.response();
        p.both(Phase::results);
    }
}

void complete() {
    Pair p;
    p.race();
    Message old = p.step();
    REQUIRE(p.g.act({Op::pause}));
    p.request();
    p.response();
    p.both(Phase::paused);
    REQUIRE(!p.g.submit({}) && !p.h.window() && !p.h.resume());
    p.action({Op::chat, 2, 0, 0, "wait"});
    p.action({Op::surrender});
    p.action({Op::ready});
    REQUIRE(p.h.resume());
    p.response();
    REQUIRE(p.h.submit(keys({1})) && p.g.submit(keys({0, 9})));
    p.request();
    p.response();
    REQUIRE(p.g.window()->surrendered == 2 && p.h.window()->input.commands[1].empty());
    REQUIRE(p.g.commit({4, 5, 6, 7}));
    p.request();
    REQUIRE(p.h.commit({4, 5, 6, 7}));
    auto award = p.awards();
    const auto original = p.h.room().drivers[0].credits;
    REQUIRE(p.g.finish(award));
    auto vote = p.request();
    REQUIRE(!p.g.finish(award) && !p.h.receive(2, vote));
    REQUIRE(p.g.phase() == Phase::settling && p.h.room().drivers[0].credits == original);
    REQUIRE(p.h.finish(award));
    p.response();
    p.both(Phase::results);
    for (auto *s : {&p.h, &p.g}) {
        REQUIRE(s->room().drivers[0].credits == original + 1600);
        REQUIRE(s->room().drivers[1].points == 600 && !s->finish(award));
    }
    p.action({Op::advance});
    p.action({Op::advance});
    p.action({Op::start});
    REQUIRE(p.g.phase() == Phase::waiting && p.h.phase() == Phase::results);
    REQUIRE(p.h.act({Op::advance}));
    p.response();
    REQUIRE(p.h.act({Op::advance}));
    p.response();
    REQUIRE(p.h.act({Op::start}));
    p.response();
    p.both(Phase::course);
    REQUIRE(p.h.launch());
    p.response();
    REQUIRE(p.h.round() == 2 && p.g.round() == 2);
    REQUIRE(p.h.loaded(9) && p.g.loaded(9));
    auto last = p.request();
    p.response();
    p.both(Phase::racing);
    old.sequence = last.sequence + 1;
    REQUIRE(!p.h.receive(2, old) && !p.h.window() && p.h.stats().verified == 0);
    REQUIRE(p.h.room().drivers[0].credits == original + 1600);
}

void failures() {
    {
        Pair p;
        p.load();
        REQUIRE(p.h.loaded(8) && p.g.loaded(9));
        p.request(false);
        p.response();
        p.both(Phase::closed);
        REQUIRE(p.g.reason() == Reason::setup_mismatch);
    }
    {
        Pair p;
        p.load(Mode::championship);
        p.g.leave();
        p.request();
        REQUIRE(p.h.reason() == Reason::disconnected);
    }
    {
        Pair p;
        p.race();
        REQUIRE(p.h.submit(keys({1})) && p.g.submit(keys({0, 4})));
        p.request();
        p.response();
        REQUIRE(p.h.commit({11, 12, 13, 14}) && p.g.commit({11, 12, 15, 14}));
        p.request(false);
        p.response();
        REQUIRE(p.h.stats().mismatch == 2 && p.g.reason() == Reason::desync);
    }
    {
        Pair p;
        p.race();
        p.step();
        auto v = p.awards();
        REQUIRE(p.h.finish(v));
        ++v.humans[0].points;
        REQUIRE(p.g.finish(v));
        p.request(false);
        p.response();
        REQUIRE(p.h.room().drivers[0].points == 0 && p.g.reason() == Reason::settlement_mismatch);
    }
    {
        Pair p;
        p.race();
        REQUIRE(p.g.submit(keys({0, 8})) && p.h.submit(keys({1})));
        p.request();
        auto out = p.h.poll();
        REQUIRE(out);
        std::get<Bundle>(out->message.payload).input.commands[1] = command_from_mask(4);
        REQUIRE(!p.g.receive(host_id, out->message) && p.g.reason() == Reason::desync);
    }
    {
        Pair p;
        p.race();
        p.h.lost(2);
        REQUIRE(p.h.phase() == Phase::paused && p.h.room().drivers[1].surrendered);
        REQUIRE(p.h.resume() && p.h.submit(keys({1})) && p.h.window()->surrendered == 2);
    }
    {
        Pair p;
        p.h.update(10500);
        REQUIRE(p.h.room().drivers.size() == 1);
        p.response();
        REQUIRE(p.g.reason() == Reason::timeout);
    }
    {
        Pair p;
        p.race();
        p.h.update(532);
        REQUIRE(p.g.submit(keys({0, 1})));
        p.request();
        p.h.update(10500);
        REQUIRE(p.h.phase() == Phase::racing);
        p.h.update(10532);
        REQUIRE(p.h.phase() == Phase::paused && p.h.room().drivers[1].surrendered);
    }
    {
        Pair p;
        p.race();
        for (int i = 1; i < 20; ++i) {
            p.h.update(500 + 500 * i);
            p.g.update(500 + 500 * i);
            p.request();
            p.response();
        }
        p.h.update(10500);
        REQUIRE(p.h.reason() == Reason::timeout); // heartbeats alone cannot mask a stall
    }
}

void admission() {
    Session h, g, third;
    std::vector<Seat> seats(4, Seat{"Same", 1});
    REQUIRE(!h.host(7, 6, {}) && h.host(7, 6, seats) && g.join(7, seats));
    transfer(g, h, 2, 1);
    transfer(h, g, 1, 2);
    REQUIRE(h.room().drivers.size() == 8 && valid(h.room()));
    REQUIRE(third.join(7, {{"Overflow", 7}}));
    transfer(third, h, 3, 1, false);
    transfer(h, third, 1, 3);
    REQUIRE(third.reason() == Reason::full);
    g.leave();
    transfer(g, h, 2, 1);
    REQUIRE(!h.room().find(2, 0) && h.room().drivers.size() == 4);
    third.reset();
    g.reset();
    REQUIRE(g.join(7, {{"Same", 1}, {"Other", 4}}));
    REQUIRE(third.join(7, {{"Same", 1}}));
    transfer(g, h, 4, 1);
    transfer(h, g, 1, 4);
    transfer(third, h, 5, 1);
    transfer(h, g, 1, 4);
    transfer(h, third, 1, 5);
    REQUIRE(h.room().drivers.size() == 7);
    auto keep = h.room().drivers[6].id;
    g.leave();
    transfer(g, h, 4, 1);
    transfer(h, third, 1, 5);
    REQUIRE(third.room().drivers.size() == 5 && third.room().drivers[4].id == keep);
    Session legacy({1, 1, 0});
    REQUIRE(legacy.join(7, {{"Old", 1}}));
    transfer(legacy, h, 6, 1, false);
    transfer(h, legacy, 1, 6);
    REQUIRE(legacy.reason() == Reason::rules);
    // A peer with the same rules but different simulation arithmetic.
    Session other_arithmetic({rules_version, lockstep, 0, 0x5eed});
    REQUIRE(other_arithmetic.join(7, {{"Arm", 1}}));
    transfer(other_arithmetic, h, 7, 1, false);
    transfer(h, other_arithmetic, 1, 7);
    REQUIRE(other_arithmetic.reason() == Reason::rules);
}

void fun_rematch() {
    for (auto mode : {Mode::deathmatch, Mode::capture, Mode::keep}) {
        Pair p;
        p.race(mode);
        p.step();
        auto award = p.awards();
        REQUIRE(p.g.finish(award));
        p.request();
        REQUIRE(p.h.finish(award));
        p.response();
        p.both(Phase::results);
        p.action({Op::advance});
        p.action({Op::advance});
        REQUIRE(p.g.phase() == Phase::waiting && p.h.phase() == Phase::results);
        REQUIRE(p.h.act({Op::advance}));
        p.response();
        REQUIRE(p.h.phase() == Phase::rating && p.g.room().peer(host_id)->phase == Phase::rating);
        REQUIRE(p.h.act({Op::advance}));
        p.response();
        p.both(Phase::course);
        REQUIRE(p.h.launch());
        p.response();
        p.both(Phase::loading);
        REQUIRE(p.g.round() == 2 && p.g.room().drivers[1].car->model == 1);
    }
}

void alone() {
    for (auto mode :
         {Mode::versus, Mode::deathmatch, Mode::capture, Mode::keep, Mode::championship}) {
        Session h;
        REQUIRE(h.host(1, 2, {{"Solo", 1}}));
        REQUIRE(h.choose(mode) && h.options() && h.configure({mode}) && h.shop());
        REQUIRE(!h.act({Op::buy_car, 1, 7}));
        REQUIRE(h.act({Op::buy_car, 1, 0}) && h.act({Op::start}));
        if (mode != Mode::championship)
            REQUIRE(h.launch());
        REQUIRE(h.loaded(3) && h.submit(keys({1})) && h.window() && h.commit({1, 2, 3, 4}));
        REQUIRE(h.finish({145, {{1, 100, 101, true}}, true}));
        REQUIRE(h.act({Op::advance}) && h.act({Op::advance}) && h.phase() == Phase::ending);
    }
}
} // namespace

int main() {
    menu();
    crossed_menu_actions();
    complete();
    pause_at_boundary();
    failures();
    admission();
    fun_rematch();
    alone();
}

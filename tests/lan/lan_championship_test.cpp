#include "navigation_checks.hpp"
#include "mcr/app/frontend_lan.hpp"
#include "mcr/app/race_session.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <utility>

namespace {
using namespace mcr;
using namespace app;
using namespace lan;
using namespace simulation;
using test::Window;
using A = FrontendAction;
using S = FrontendScreen;

// Feed a classified order to the same result builder as the race. The
// car driving and finish detection are covered by the grid and app tests.
void finish(FrontendRaceRecord &record, const std::array<std::size_t, 8> &order) {
    auto &game = record.championship.value();
    std::array<bool, 8> cpu{};
    for (std::size_t i = 0; i < cpu.size(); ++i)
        cpu[i] = game.participants[i].cpu.has_value();
    VersusResults results(cpu);
    for (std::size_t place = 0; place < order.size(); ++place) {
        const auto id = order[place];
        const VersusStanding row{id, place, cpu[id]};
        game.starts.slots[id] = place;
        record.circuit_finish.push_back({id, results.award(row, 1), cpu[id] ? "Computer" : ""});
    }
}

struct Pair {
    Window host{true, nullptr}, guest{false, nullptr}; // Alpha + Foxtrot / Echo
    RaceSession left, right;
    Session &h = host.session;
    Session &g = guest.session;

    void sync() {
        host.accept(guest);
        guest.accept(host);
        // The application projects every frame, also with no messages.
        for (auto *w : {&host, &guest})
            if (w->session.phase() != Phase::closed)
                (void)w->menu.sync(w->state, w->session);
    }

    Pair() {
        sync();
        REQUIRE(g.act({Op::ready}));
        sync();
        REQUIRE(h.options() && h.configure({Mode::championship, 0}) && h.shop());
        sync();
        REQUIRE(h.act({Op::buy_car, 1, 0}) && h.act({Op::buy_car, 2, 1}));
        REQUIRE(g.act({Op::buy_car, 3, 0}));
        sync();
        left.begin_network(h);
        right.begin_network(g);
        REQUIRE(left.championship()->progress.mode == ChampionshipMode::local);
        REQUIRE(left.championship()->participants[3].cpu);
    }

    // Without the guest, the host drives its surviving seat alone. The
    // guest's rows are replacement CPUs in the shared roster.
    void race(unsigned n, const std::array<std::size_t, 8> &order, bool terminal,
              bool guest_present = true) {
        if (h.phase() == Phase::garage)
            REQUIRE(h.act({Op::start}));
        if (guest_present && g.phase() == Phase::garage)
            REQUIRE(g.act({Op::start}));
        sync();
        REQUIRE(h.phase() == Phase::loading);
        REQUIRE(!guest_present || g.phase() == Phase::loading);
        auto a = left.prepare_network(host.state, h, host.menu);
        std::optional<RaceLaunch> b;
        if (guest_present)
            b = right.prepare_network(guest.state, g, guest.menu);
        REQUIRE(!a.fun() && !a.time_trial() && !a.record.versus);
        // The effects stream continues from the previous round's end.
        REQUIRE(a.record.effects_rng == (n ? 0x1000U + n - 1 : 0U));
        REQUIRE(!b || b->record.effects_rng == a.record.effects_rng);
        REQUIRE(a.course == n/10*5 + n%5 && (!b || b->course == a.course));
        auto &roster = *a.record.championship;
        REQUIRE(roster.course() == a.course && roster.progress.race == n%10);
        for (std::size_t i = 0; i < 3; ++i) {
            const auto &d = h.room().drivers[i];
            REQUIRE(roster.progress.human[i] == d.active);
            REQUIRE(roster.participants[i].cpu.has_value() == !d.active);
            if (d.active) {
                REQUIRE(roster.participants[i].car == d.car);
                REQUIRE(roster.progress.ledger[i].credits == d.credits);
                REQUIRE(roster.progress.ledger[i].points == d.points);
                REQUIRE(roster.participants[i].driver_slot == host.menu.slot(d));
                if (b)
                    REQUIRE(b->record.championship->participants[i].driver_slot ==
                            guest.menu.slot(d));
            }
        }
        const auto digest = network_setup_digest(a.record);
        REQUIRE(!b || network_setup_digest(b->record) == digest);
        if (!n) {
            auto altered = a.record;
            ++altered.championship->progress.ledger[6].cumulative_fields[1];
            REQUIRE(network_setup_digest(altered) != digest);
            altered = a.record;
            ++altered.championship->paint_cursor;
            REQUIRE(network_setup_digest(altered) != digest);
            altered = a.record;
            ++altered.championship->participants[3].cpu->credits;
            REQUIRE(network_setup_digest(altered) != digest);
        }
        if (n >= 10) {
            // Only Foxtrot survived league A. Alpha's and Echo's rows are
            // CPUs with their own names and no interactive buttons.
            const auto &inputs = a.record.local_inputs;
            REQUIRE(inputs[0].race_row == 1 && inputs[0].profile_slot == 2);
            REQUIRE(inputs[1].race_row == championship_no_driver);
            REQUIRE(a.model == roster.participants[1].car.model);
            REQUIRE(a.paint == roster.participants[1].paint);
            auto panel = host.state.network_panel;
            left.network_opponents(panel, {});
            REQUIRE(panel.rows.size() == 8 && panel.rows[0].name == "CPU 0");
            REQUIRE(panel.rows[2].name == "CPU 2" && !panel.rows[2].kick);
            REQUIRE(!panel.rows[0].kick && !panel.rows[0].surrender);
        }
        REQUIRE(h.loaded(digest) && (!guest_present || g.loaded(digest)));
        sync();
        if (n >= 10)
            REQUIRE(!h.submit({command_from_mask(1)}));
        REQUIRE(h.submit({Command{}, command_from_mask(1)}) && (!guest_present || g.submit({})));
        sync();
        REQUIRE(h.window() && (!guest_present || g.window()));
        REQUIRE(h.commit({2, 3, 4, 5}) && (!guest_present || g.commit({2, 3, 4, 5})));
        sync();
        finish(a.record, order);
        a.record.effects_rng = 0x1000U + n;
        if (b) {
            finish(b->record, order);
            b->record.effects_rng = a.record.effects_rng;
        }
        const auto before = h.room().drivers[1].credits;
        const auto l = left.settle_network(host.state.post_race, std::move(a));
        if (b) {
            const auto r = right.settle_network(guest.state.post_race, std::move(*b));
            REQUIRE(l.ledger == r.ledger && l.humans == r.humans && r.terminal == terminal);
            REQUIRE(g.finish(r));
        }
        REQUIRE(l.terminal == terminal);
        REQUIRE(h.finish(l));
        // A lone peer's vote is the agreement. Otherwise the ledger waits.
        REQUIRE((h.room().drivers[1].credits == before) == guest_present);
        sync();
        REQUIRE(h.phase() == Phase::results);
        REQUIRE(!guest_present || g.phase() == Phase::results);
        const auto &report = host.state.post_race;
        REQUIRE(report.rows.size() == 8 && report.league == n/10 && report.race == 1+n%10);
        REQUIRE(!report.promotion && !guest.state.post_race.promotion);
        REQUIRE(!report.fun_result && !report.versus_result);
        REQUIRE(!guest_present || h.room().drivers[1].credits == g.room().drivers[1].credits);
        if (order[0] == 1) {
            REQUIRE(report.rows.front().name == "Foxtrot");
            REQUIRE(h.room().drivers[1].credits == before + report.rows.front().total);
            REQUIRE(report.rows.front().rating_points == static_cast<int>(1000*(1+n%10)));
            if (!terminal)
                REQUIRE(h.room().drivers[1].points == static_cast<int>(1000*((n+1)%10)));
        }
        REQUIRE(!h.finish(l));
        if (terminal)
            REQUIRE(lan_leaves_after_settlement(h) &&
                    (!guest_present || lan_leaves_after_settlement(g)));
    }

    // Mirrors play_network after an agreed ledger: close the session and
    // continue with local screens.
    void depart(Window &w) {
        auto &s = w.session;
        REQUIRE(lan_leaves_after_settlement(s));
        const bool hosting = s.hosting();
        const bool terminal = s.terminal();
        s.leave();
        w.menu.exit(w.state, Reason::left);
        w.state.screen = S::race_results;
        if (!terminal)
            w.state.post_race.outcome = PostRaceOutcome::not_qualified;
        REQUIRE(s.phase() == Phase::closed && !w.state.lan.live);
        REQUIRE(s.reason() == (hosting ? Reason::host_quit : Reason::left));
        sync();
    }

    void rating() {
        for (auto *w : {&guest, &host}) {
            if (w->session.phase() != Phase::results)
                continue;
            w->click(A::championship_results_ok);
        }
        sync();
        REQUIRE(h.phase() == Phase::rating || h.phase() == Phase::closed);
    }
};

void champion() {
    Pair pair;
    auto &host = pair.host;
    auto &guest = pair.guest;
    for (unsigned n = 0; n < 80; ++n) {
        const bool present = n < 10;
        pair.race(n, {1,3,4,5,6,7,0,2}, n == 79, present);
        if (n == 9) {
            // Alpha and Echo failed the league. Each peer that keeps a seat
            // posts caption 0x163 for every unqualified human.
            REQUIRE(pair.h.room().chat == (std::vector<std::string>{
                "Alpha could not qualify!", "Echo could not qualify!"}));
            REQUIRE(!lan_leaves_after_settlement(pair.h));
            REQUIRE(lan_leaves_after_settlement(pair.g));
            pair.depart(guest);
            REQUIRE(pair.h.phase() == Phase::results && !pair.h.room().connected(pair.g.id()));
            // 0x432450 already removed Echo's player, so the departure
            // adds no "has left" line (original 20261215T184742Z-2524235).
            REQUIRE(pair.h.room().chat.size() == 2);
            // The guest reads its own results, rating and Game Over, then Main.
            for (const auto action : {A::championship_results_ok, A::overall_rating_ok})
                REQUIRE(apply_frontend_action(guest.state, action).status ==
                        FrontendTransitionStatus::transitioned);
            REQUIRE(guest.state.screen == S::not_qualified);
            REQUIRE(guest.state.post_race.eliminated == std::vector<std::string>{"Echo"});
            REQUIRE(apply_frontend_action(guest.state, A::not_qualified_ok).to == S::main_menu);
            REQUIRE(guest.state.saved_championships[1].credits == 31560);
            REQUIRE(!pair.h.act({Op::buy_car, 1, 0}));
        }
        pair.rating();
        if (n == 79) {
            REQUIRE(host.state.post_race.outcome == PostRaceOutcome::winner);
            REQUIRE(host.state.post_race.ending_playbacks == 1);
            break;
        }
        if (present && n != 9)
            guest.click(A::overall_rating_ok);
        host.click(A::overall_rating_ok);
        if (n == 9) {
            REQUIRE(host.state.screen == S::not_qualified);
            REQUIRE(host.state.post_race.eliminated == std::vector<std::string>{"Alpha"});
            host.click(A::not_qualified_ok);
        }
        if (n%10 == 9) {
            REQUIRE(host.state.screen == S::new_league);
            REQUIRE(host.state.championship_league == n/10+1);
            REQUIRE(host.state.championship_race == 0);
            host.click(A::new_league_ok);
        }
        pair.sync();
        REQUIRE(host.state.screen == S::championship_menu);
        if (n >= 9) {
            REQUIRE(host.state.local_player_count == 1 && host.state.championship_slots[0] == 2);
            REQUIRE(host.state.championship_points[0] == pair.h.room().drivers[1].points);
        }
    }
    REQUIRE(host.state.saved_championships[1].credits == 31560);
}

// When the host keeps no seat, it stays through Results and Overall
// Rating, and its Rating Ok moves everyone to Game Over naming only the
// host's drivers. Each peer then leaves on its own OK, with no notice
// (D-51: the original host closes before Results instead, and the
// qualified guest hangs in barrier 3, pair 20261216T135803Z-2985770).
enum class Ending { guest_first, host_first, host_lost };

void host_eliminated(Ending ending) {
    Pair pair;
    auto &host = pair.host;
    auto &guest = pair.guest;
    for (unsigned n = 0; n < 10; ++n) {
        pair.race(n, {2,3,4,5,6,7,0,1}, false);
        if (n == 9)
            break;
        pair.rating();
        guest.click(A::overall_rating_ok);
        host.click(A::overall_rating_ok);
        pair.sync();
    }
    REQUIRE(pair.h.room().chat == (std::vector<std::string>{
        "Alpha could not qualify!", "Foxtrot could not qualify!"}));
    REQUIRE(pair.h.disqualified() == (std::vector<std::size_t>{0, 1}));
    REQUIRE(lan_host_eliminated(pair.h) && !lan_host_eliminated(pair.g));
    REQUIRE(!lan_leaves_after_settlement(pair.h) && !lan_leaves_after_settlement(pair.g));
    REQUIRE(lan_host_disqualified(pair.g) == (std::vector<std::string>{"Alpha", "Foxtrot"}));
    // Mirrors play_network: the host's own Game Over follows its rating.
    host.state.post_race.outcome = PostRaceOutcome::not_qualified;
    pair.rating();
    REQUIRE(pair.h.phase() == Phase::rating && pair.g.phase() == Phase::rating);
    REQUIRE(host.state.screen == S::overall_rating && guest.state.screen == S::overall_rating);
    host.click(A::overall_rating_ok);
    REQUIRE(pair.h.phase() == Phase::ending && host.state.screen == S::not_qualified);
    REQUIRE(host.state.post_race.eliminated == (std::vector<std::string>{"Alpha", "Foxtrot"}));
    pair.sync();
    // The guest shows Game Over with the host's drivers and keeps its session.
    REQUIRE(pair.g.phase() == Phase::ending && guest.state.screen == S::not_qualified);
    REQUIRE(guest.state.lan.live && guest.state.lan.error.empty());
    REQUIRE(guest.state.post_race.eliminated == (std::vector<std::string>{"Alpha", "Foxtrot"}));
    // Each peer's Game Over is its own: the eliminated original host closed
    // its session at the end of race 10 (0x419dca), so nothing it does later
    // can reach a guest. The guest's OK leaves; the host stays on Game Over.
    const auto offline_ok = [](FrontendNavigationState &state) {
        REQUIRE(apply_frontend_action(state, A::not_qualified_ok).to == S::not_qualified);
        REQUIRE(apply_frontend_action(state, A::not_qualified_ok).to == S::main_menu);
    };
    switch (ending) {
    case Ending::guest_first:
        guest.click(A::not_qualified_ok);
        REQUIRE(guest.state.screen == S::not_qualified && pair.g.phase() == Phase::ending);
        guest.click(A::not_qualified_ok);
        REQUIRE(pair.g.phase() == Phase::closed && pair.g.reason() == Reason::left);
        REQUIRE(guest.state.screen == S::main_menu && !guest.state.lan.live);
        REQUIRE(guest.state.lan.error.empty());
        pair.sync();
        REQUIRE(pair.h.phase() == Phase::ending && host.state.screen == S::not_qualified);
        REQUIRE(host.state.lan.live && host.state.lan.error.empty());
        host.click(A::not_qualified_ok);
        host.click(A::not_qualified_ok);
        REQUIRE(pair.h.phase() == Phase::closed && pair.h.reason() == Reason::eliminated);
        REQUIRE(host.state.screen == S::main_menu && host.state.lan.error.empty());
        break;
    case Ending::host_first:
        host.click(A::not_qualified_ok);
        REQUIRE(host.state.screen == S::not_qualified && pair.h.phase() == Phase::ending);
        host.click(A::not_qualified_ok);
        REQUIRE(pair.h.phase() == Phase::closed && pair.h.reason() == Reason::eliminated);
        REQUIRE(host.state.screen == S::main_menu && !host.state.lan.live);
        pair.sync();
        // The host's departure leaves the guest's Game Over up, no notice.
        REQUIRE(pair.g.phase() == Phase::closed && pair.g.reason() == Reason::eliminated);
        REQUIRE(guest.state.screen == S::not_qualified && !guest.state.lan.live);
        REQUIRE(guest.state.lan.error.empty() && !guest.state.network_session);
        offline_ok(guest.state);
        break;
    case Ending::host_lost:
        // A host that crashes or stops answering there: the closed link or
        // the receive timeout ends the session under the same Game Over.
        pair.g.lost(1, Reason::timeout);
        REQUIRE(pair.g.phase() == Phase::closed && pair.g.reason() == Reason::timeout);
        guest.menu.exit(guest.state, pair.g.reason());
        REQUIRE(guest.state.screen == S::not_qualified && !guest.state.lan.live);
        REQUIRE(guest.state.lan.error.empty());
        offline_ok(guest.state);
        return;
    }
    REQUIRE(host.state.saved_championships[1].credits == 31560);
    REQUIRE(guest.state.saved_championships[1].credits == 31560);
}

void every_roster_size() {
    constexpr std::array<std::uint8_t, 8> emblems{12, 0, 1, 7, 3, 5, 10, 11};
    for (const auto difficulty : {CpuDifficulty::easy, CpuDifficulty::medium, CpuDifficulty::hard}) {
        for (std::size_t humans = 1; humans <= emblems.size(); ++humans) {
            auto game = ChampionshipSession::create_network(
                std::span{emblems}.first(humans), difficulty, 818);
            game.prepare_cpus();
            REQUIRE(game.progress.next_profile == (8 - humans) + static_cast<unsigned>(difficulty)*11);
            REQUIRE(game.course() == 0 && game.progress.difficulty == difficulty);
            for (std::size_t row = 0; row < 8; ++row) {
                const auto &p = game.participants[row];
                REQUIRE(game.progress.human[row] == (row < humans));
                REQUIRE(p.cpu.has_value() == (row >= humans));
                REQUIRE(p.driver_slot == frontend_no_player);
                if (row < humans) {
                    REQUIRE(p.paint == emblems[row]);
                    REQUIRE(game.progress.ledger[row].credits == 11500);
                }
            }
            // Only the final human survives. Exercise CPU installation
            // even when the grid had no computers in the first league.
            game.progress.race = 9;
            game.progress.ledger[humans-1].points = championship_threshold(0, difficulty);
            const auto transition = game.advance();
            REQUIRE(transition.outcome == ChampionshipOutcome::promotion && !transition.save);
            std::array<bool, 13> seen{};
            for (std::size_t row = 0; row < 8; ++row) {
                const auto &p = game.participants[row];
                REQUIRE(game.progress.human[row] == (row == humans-1));
                REQUIRE(p.cpu.has_value() == (row != humans-1));
                REQUIRE(p.paint < seen.size() && !seen[p.paint]);
                seen[p.paint] = true;
                REQUIRE(game.progress.ledger[row].points == 0);
            }
        }
    }
}

void eliminated() {
    Pair pair;
    for (unsigned n = 0; n < 10; ++n) {
        // Three human rows, last three places. Sixth earns 1000 over
        // the league, below the Easy threshold of 1400.
        pair.race(n, {3,4,5,6,7,1,2,0}, n == 9);
        pair.rating();
        if (n < 9) {
            pair.guest.click(A::overall_rating_ok);
            pair.host.click(A::overall_rating_ok);
            pair.sync();
        }
    }
    REQUIRE(pair.host.state.post_race.outcome == PostRaceOutcome::not_qualified);
    REQUIRE(pair.host.state.post_race.eliminated.size() == 2);
    REQUIRE(pair.guest.state.post_race.eliminated.size() == 1);
    REQUIRE(!pair.host.state.post_race.ending_playbacks);
    REQUIRE(pair.g.act({Op::advance}) && pair.h.act({Op::advance}));
    pair.sync();
    REQUIRE(pair.g.phase() == Phase::ending && pair.h.phase() == Phase::ending);
}

} // namespace

int main() {
    every_roster_size();
    champion();
    host_eliminated(Ending::guest_first);
    host_eliminated(Ending::host_first);
    host_eliminated(Ending::host_lost);
    eliminated();
}

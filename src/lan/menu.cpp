#include "mcr/lan/session.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/simulation/championship.hpp"

#include <algorithm>

namespace mcr::lan {
namespace {

// Replay the menu operation on the host. No request carries a balance,
// upgrade level or arbitrary replacement vehicle.
bool purchase(Driver &d, const Action &a) {
    using namespace app;
    if (a.op == Op::buy_car) {
        auto price = frontend_vehicle_prices[a.value];
        if (d.car)
            price -= garage_trade_in_value(*d.car);
        if (d.credits < price)
            return false;
        d.credits -= price;
        d.car = VehicleLoadout{a.value};
        return true;
    }
    if (!d.car)
        return false;
    auto &car = *d.car;
    const auto slot = static_cast<GarageSlot>(a.value);
    switch (a.op) {
    case Op::buy_item:
        return garage_buy_item(car, d.credits, static_cast<GarageCategory>(a.category), a.value)
            .changed;
    case Op::upgrade:
        return garage_upgrade_slot(car, d.credits, slot).changed;
    case Op::sell:
        return garage_sell_slot(car, d.credits, slot).changed;
    case Op::swap:
        return garage_swap_front(car, a.value).changed;
    default:
        return false;
    }
}

bool can_shop(const Room &room, PeerId peer) {
    if (fun(room.settings.mode))
        return false; // rating waits for course selection
    return std::ranges::any_of(room.drivers,
                               [=](const Driver &d) { return d.peer == peer && d.active; });
}

} // namespace

void Session::revise() {
    ++room_.revision;
    for (auto &peer : room_.peers)
        peer.ready = false;
}

void Session::all(Phase next) {
    progress_ = now_;
    for (auto &p : room_.peers) {
        if (p.connected) {
            p.phase = next;
            p.ready = false;
        }
    }
}

bool Session::choose(Mode mode) {
    if (!hosting() || phase() != Phase::lobby || mode > Mode::keep)
        return false;
    if (mode == room_.settings.mode)
        return true;
    room_.settings = Settings{mode};
    revise();
    publish();
    return true;
}

bool Session::options() {
    if (!hosting() || phase() != Phase::lobby || !room_.ready())
        return false;
    if (room_.settings.mode == Mode::versus)
        room_.settings.computers = static_cast<std::uint8_t>(max_drivers - room_.drivers.size());
    // The lobby join notices are gone on the first options screen.
    room_.chat.clear();
    all(Phase::options);
    revise();
    publish();
    return true;
}

bool Session::configure(Settings settings) {
    if (!hosting() || phase() != Phase::options || !valid(settings, room_.drivers.size()) ||
        (settings.mode != room_.settings.mode && !(fun(settings.mode) && fun(room_.settings.mode))))
        return false;
    room_.settings = settings;
    revise();
    publish();
    return true;
}

bool Session::shop() {
    if (!hosting() || phase() != Phase::options)
        return false;
    all(Phase::garage);
    const auto &s = room_.settings;
    const auto money = s.mode == Mode::championship ? 11500 : app::frontend_mode_money(s.money);
    for (auto &d : room_.drivers) {
        d.credits = money;
        if (!room_.connected(d.peer))
            d.car.emplace();
    }
    revise();
    publish();
    return true;
}

bool Session::course(std::uint8_t track) {
    if (!hosting() || phase() != Phase::course ||
        track >= (fun(room_.settings.mode) ? app::frontend_fun_track_count : 35))
        return false;
    room_.course = track;
    revise();
    publish();
    return true;
}

bool Session::launch() {
    if (!hosting() || phase() != Phase::course)
        return false;
    begin_round();
    all(Phase::loading);
    publish();
    return true;
}

bool Session::resume() {
    if (!hosting() || phase() != Phase::paused || !room_.ready())
        return false;
    forget_guesses();
    all(Phase::racing);
    publish();
    distribute();
    return true;
}

void Session::stage() {
    if (!std::ranges::all_of(
            room_.peers, [](const Peer &p) { return !p.connected || p.phase == Phase::waiting; }))
        return;
    for (auto &d : room_.drivers)
        d.surrendered = !d.active || !room_.connected(d.peer);
    if (room_.settings.mode == Mode::championship) {
        // Never launch a round in which no connected peer drives.
        if (std::ranges::none_of(room_.drivers, [&](const Driver &d) {
                return d.active && room_.connected(d.peer);
            })) {
            leave(Reason::disconnected);
            return;
        }
        const auto course = simulation::championship_course(
            round_ / simulation::championship_races_per_league,
            round_ % simulation::championship_races_per_league);
        if (!course) {
            leave(Reason::setup_mismatch);
            return;
        }
        room_.course = static_cast<std::uint8_t>(*course);
        begin_round();
        all(Phase::loading);
    } else
        all(Phase::course);
}

bool Session::act(Action action) {
    if (!id_ || status_ == Phase::closed || !valid(action))
        return false;
    Request request{room_.revision, std::move(action)};
    if (hosting())
        return apply(id_, request);
    if (request.action.driver) {
        const auto it = std::ranges::find(room_.drivers, request.action.driver, &Driver::id);
        if (it == room_.drivers.end() || it->peer != id_)
            return false;
    }
    send(host_id, std::move(request));
    return status_ != Phase::closed;
}

bool Session::apply(PeerId sender, const Request &request) {
    if (!room_.connected(sender) || !valid(request.action))
        return false;
    auto &peer = *std::ranges::find(room_.peers, sender, &Peer::id);
    const auto &a = request.action;
    // Emblems use a relative operation. Concurrent clicks on two different
    // seats commute with admission and can be arbitrated in receive order.
    if (a.op != Op::chat && a.op != Op::emblem && a.op != Op::pause && a.op != Op::advance &&
        request.revision != room_.revision)
        return false;
    auto it = std::ranges::find(room_.drivers, a.driver, &Driver::id);
    if (a.driver && (it == room_.drivers.end() || it->peer != sender || !it->active))
        return false;
    switch (a.op) {
    case Op::ready:
        if (sender == host_id || (peer.phase != Phase::lobby && peer.phase != Phase::paused))
            return false;
        if (peer.ready)
            return true;
        peer.ready = true;
        break;
    case Op::emblem: {
        if (peer.phase != Phase::lobby || request.revision > room_.revision)
            return false;
        std::array<std::uint8_t, max_drivers> emblems{};
        std::ranges::transform(room_.drivers, emblems.begin(),
                               [](const Driver &d) { return d.identity.emblem; });
        it->identity.emblem = app::next_frontend_emblem(
            it->identity.emblem, std::span{emblems}.first(room_.drivers.size()));
        revise();
        break;
    }
    case Op::chat: {
        if (peer.phase == Phase::racing || peer.phase == Phase::loading)
            return false;
        const auto *author = a.driver ? &*it : room_.find(sender, 0);
        if (!author)
            return false;
        line(author->identity.name + "> " + a.text);
        break;
    }
    case Op::buy_car:
    case Op::buy_item:
    case Op::upgrade:
    case Op::sell:
    case Op::swap:
        if (peer.phase != Phase::garage || !purchase(*it, a))
            return false;
        break;
    case Op::start:
        if (peer.phase != Phase::garage || std::ranges::any_of(room_.drivers, [=](const Driver &d) {
                return d.peer == sender && d.active && !d.car;
            }))
            return false;
        peer.phase = Phase::waiting;
        peer.ready = true;
        stage();
        break;
    case Op::pause:
        if (phase() != Phase::racing || proposal_ ||
            std::ranges::any_of(channels_,
                                [](const auto &kv) { return kv.second.vote.has_value(); }))
            return false;
        all(Phase::paused);
        revise();
        break;
    case Op::surrender:
        if (peer.phase != Phase::paused)
            return false;
        for (auto &d : room_.drivers)
            if (d.peer == sender && !d.surrendered && (!a.driver || a.driver == d.id)) {
                d.surrendered = true;
                line(d.identity.name + " has surrendered!");
            }
        break;
    case Op::advance:
        if (peer.phase == Phase::results)
            peer.phase = Phase::rating;
        else if (peer.phase == Phase::rating) {
            if (terminal_)
                peer.phase = Phase::ending;
            else if (sender == host_id &&
                     std::ranges::none_of(room_.drivers, [](const Driver &d) {
                         return d.active && d.peer == host_id;
                     }))
                // D-51: an eliminated host's rating ends the league.
                // Every peer shows Game Over until the host leaves its own.
                all(Phase::ending);
            else {
                peer.phase = can_shop(room_, sender) ? Phase::garage : Phase::waiting;
                peer.ready = peer.phase == Phase::waiting;
                stage();
            }
        } else
            return false;
        break;
    }
    publish();
    return true;
}

} // namespace mcr::lan

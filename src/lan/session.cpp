#include "mcr/lan/session.hpp"

#include "mcr/app/frontend_navigation.hpp"

#include <algorithm>
#include <limits>

namespace mcr::lan {
namespace {

constexpr std::uint64_t heartbeat_ms = 500;

bool admissible(const std::vector<Seat> &seats) noexcept {
    return !seats.empty() && seats.size() <= max_seats &&
           std::ranges::all_of(seats, [](const Seat &s) { return valid(s); });
}

// Each reliable snapshot contains the peer's own menu position. A peer
// may already be shopping while another is reading the previous results.
bool can_enter(Phase from, Phase to) {
    if (from == to)
        return true;
    switch (from) {
    case Phase::lobby:
        return to == Phase::options;
    case Phase::options:
        return to == Phase::garage;
    case Phase::rating:
        if (to == Phase::garage || to == Phase::ending)
            return true;
        [[fallthrough]];
    case Phase::garage:
        // Ending also follows an eliminated host's Overall Rating, wherever
        // the qualified peers are in the next league's menus.
        return to == Phase::waiting || to == Phase::course || to == Phase::loading ||
               to == Phase::ending;
    case Phase::waiting:
        return to == Phase::course || to == Phase::loading || to == Phase::ending;
    case Phase::course:
        return to == Phase::loading;
    case Phase::loading:
        return to == Phase::racing;
    case Phase::racing:
        return to == Phase::paused;
    case Phase::paused:
        return to == Phase::racing;
    case Phase::settling:
        return to == Phase::racing || to == Phase::results || to == Phase::paused;
    case Phase::results:
        return to == Phase::rating;
    default:
        return false;
    }
}

bool watching(Phase phase) noexcept {
    return phase == Phase::racing || phase == Phase::settling || phase == Phase::loading;
}
} // namespace

Phase Session::phase() const noexcept {
    if (status_ == Phase::closed || status_ == Phase::browsing || status_ == Phase::connecting)
        return status_;
    const auto *self = room_.peer(id_);
    if (!self)
        return Phase::closed;
    if (self->phase == Phase::racing && proposal_)
        return Phase::settling;
    return self->phase;
}

void Session::reset() {
    auto now = now_;
    *this = Session{compatibility_};
    now_ = now;
}

void Session::add(PeerId id, const std::vector<Seat> &seats) {
    room_.peers.push_back(Peer{id});
    for (const auto &seat : seats) {
        Driver d;
        d.id = next_driver_++;
        d.peer = id;
        d.seat = static_cast<std::uint8_t>(&seat - seats.data());
        d.identity = seat;
        while (std::ranges::any_of(room_.drivers, [&](const Driver &other) {
            return other.identity.emblem == d.identity.emblem;
        }))
            d.identity.emblem = (d.identity.emblem + 1) % app::frontend_emblem_count;
        room_.drivers.push_back(std::move(d));
    }
    channels_[id].last_rx = now_;
}

bool Session::host(Generation id, std::uint32_t seed, const std::vector<Seat> &seats) {
    if (status_ != Phase::browsing || !id || !admissible(seats))
        return false;
    generation_ = id;
    id_ = host_id;
    room_.seed = seed;
    add(host_id, seats);
    status_ = Phase::lobby;
    return true;
}

bool Session::join(Generation id, const std::vector<Seat> &seats) {
    if (status_ != Phase::browsing || !id || !admissible(seats))
        return false;
    generation_ = id;
    requested_ = seats;
    channels_[host_id].last_rx = now_;
    status_ = Phase::connecting;
    send(host_id, Hello{compatibility_, seats});
    return true;
}

bool Session::admit(PeerId link, const Message &m, const Hello &hello) {
    if (link <= host_id || m.sender || m.sequence != 1 || m.round || channels_.contains(link))
        return false;
    Reason problem = compatible(compatibility_, hello.compatibility);
    if (phase() != Phase::lobby)
        problem = Reason::started;
    else if (!admissible(hello.seats))
        problem = Reason::malformed;
    else if (hello.seats.size() + room_.drivers.size() > max_drivers)
        problem = Reason::full;
    if (problem != Reason::none) {
        send(link, Bye{problem});
        channels_.erase(link);
        return false;
    }
    add(link, hello.seats);
    for (const auto &seat : hello.seats)
        line(seat.name + " has joined the game!");
    channels_.at(link).received = 1;
    revise();
    publish();
    return true;
}

void Session::send(PeerId to, Payload payload) {
    if (status_ == Phase::closed)
        return;
    if (outgoing_.size() >= max_output) {
        outgoing_.clear();
        close(Reason::overloaded);
        return;
    }
    auto &channel = channels_[to];
    outgoing_.push_back({to, {generation_, round_, id_, ++channel.sent, std::move(payload)}});
    stats_.peak_output = std::max(stats_.peak_output, outgoing_.size());
}

std::optional<Outgoing> Session::poll() {
    if (outgoing_.empty())
        return {};
    Outgoing next = std::move(outgoing_.front());
    outgoing_.pop_front();
    return next;
}

void Session::line(std::string text) {
    if (room_.chat.size() == max_lines)
        room_.chat.erase(room_.chat.begin());
    room_.chat.push_back(std::move(text));
}

void Session::publish() {
    if (status_ == Phase::closed)
        return;
    ++updates_;
    for (const auto &peer : room_.peers) {
        if (peer.connected && peer.id != id_)
            send(peer.id, State{peer.id, room_});
    }
}

bool Session::install(std::uint32_t round, const State &state) {
    const auto &r = state.room;
    const auto *p = r.peer(state.recipient);
    if (state.recipient <= host_id || !p || !p->connected || !valid(r) ||
        r.revision < room_.revision || round < round_ || round > round_ + 1)
        return false;
    if (!id_) {
        if (round || p->phase != Phase::lobby || status_ != Phase::connecting)
            return false;
        for (std::size_t i = 0; i < requested_.size(); ++i) {
            const auto *d = r.find(state.recipient, static_cast<std::uint8_t>(i));
            if (!d || d->identity.name != requested_[i].name)
                return false;
        }
        if (r.find(state.recipient, static_cast<std::uint8_t>(requested_.size())))
            return false;
        id_ = state.recipient;
        status_ = Phase::lobby;
    } else {
        if (state.recipient != id_ || r.seed != room_.seed || !can_enter(phase(), p->phase) ||
            (p->phase == Phase::loading && phase() != Phase::loading && round == round_) ||
            (phase() > Phase::options && r.settings != room_.settings) ||
            (phase() != Phase::lobby && r.peers.size() != room_.peers.size()))
            return false;
        for (const auto &d : room_.drivers) {
            const auto *next = r.find(d.peer, d.seat);
            if (phase() == Phase::lobby && d.peer != id_ && !next)
                continue;
            if (!next || next->id != d.id || next->identity.name != d.identity.name ||
                (phase() != Phase::lobby && d.identity.emblem != next->identity.emblem))
                return false;
        }
        if (phase() != Phase::lobby && r.drivers.size() != room_.drivers.size())
            return false;
    }
    if (round != round_) {
        if (p->phase != Phase::loading || (phase() != Phase::waiting && phase() != Phase::course &&
                                           phase() != Phase::garage && phase() != Phase::rating))
            return false;
        begin_round();
    }
    if (p->phase == Phase::racing && phase() != Phase::paused && phase() != Phase::racing &&
        phase() != Phase::settling && (phase() != Phase::loading || !channels_.at(host_id).setup))
        return false;
    if (p->phase == Phase::results && phase() != Phase::results) {
        if (!proposal_ || r.drivers.size() != proposal_->humans.size())
            return false;
        for (std::size_t i = 0; i < r.drivers.size(); ++i) {
            const auto &a = proposal_->humans[i];
            const auto &d = r.drivers[i];
            if (a.driver != d.id || a.credits != d.credits || a.points != d.points ||
                a.active != d.active) {
                close(Reason::settlement_mismatch);
                return false;
            }
        }
        terminal_ = proposal_->terminal;
        disqualified_.clear();
        for (std::size_t i = 0; i < r.drivers.size(); ++i)
            if (room_.drivers[i].active && !r.drivers[i].active)
                disqualified_.push_back(i);
        proposal_.reset();
        stats_.verified = stats_.consumed;
    }
    if (phase() != p->phase)
        progress_ = now_;
    if (phase() == Phase::paused && p->phase == Phase::racing)
        forget_guesses();
    room_ = r;
    ++updates_;
    return true;
}

bool Session::receive(PeerId link, const Message &m) {
    if (status_ == Phase::closed || !generation_ || m.session != generation_ || link == id_ ||
        (!hosting() && link != host_id))
        return false;
    if (hosting()) {
        if (auto *hello = std::get_if<Hello>(&m.payload))
            return admit(link, m, *hello);
    }
    auto it = channels_.find(link);
    if (it == channels_.end() || m.sender != link || m.sequence != it->second.received + 1)
        return false;
    auto &ch = it->second;
    ++ch.received;
    ch.last_rx = now_;
    if (auto *end = std::get_if<Bye>(&m.payload)) {
        if (hosting()) {
            if (end->reason == Reason::load_failed || end->reason == Reason::desync ||
                end->reason == Reason::setup_mismatch || end->reason == Reason::settlement_mismatch)
                leave(end->reason);
            else
                drop(link, Reason::left);
        } else
            close(end->reason);
        return true;
    }
    if (auto *s = std::get_if<State>(&m.payload)) {
        if (hosting())
            return false;
        return install(m.round, *s);
    }
    if (m.round != round_ || !id_)
        return false;
    if (std::holds_alternative<Ping>(m.payload))
        return true;
    if (hosting())
        return accept(link, m.payload);
    if (const auto *b = std::get_if<Bundle>(&m.payload))
        return deliver(*b);
    return false;
}

void Session::close(Reason reason) {
    reason_ = reason;
    status_ = Phase::closed;
    proposal_.reset();
    windows_.clear();
}

void Session::leave(Reason reason) {
    if (status_ == Phase::closed || status_ == Phase::browsing)
        return;
    if (hosting() && reason == Reason::left)
        reason = Reason::host_quit;
    for (const auto &[link, ch] : channels_) {
        if (link != id_)
            send(link, Bye{reason});
    }
    close(reason);
}

bool Session::kick(PeerId peer) {
    if (!hosting() || peer == id_ || !room_.connected(peer) ||
        (phase() != Phase::lobby && phase() != Phase::paused && phase() != Phase::waiting))
        return false;
    drop(peer, Reason::kicked);
    return true;
}

void Session::drop(PeerId peer, Reason reason) {
    if (!room_.connected(peer) || peer == host_id)
        return;
    if (reason == Reason::kicked || reason == Reason::timeout)
        send(peer, Bye{reason});
    channels_.erase(peer);
    // A driver that failed to qualify was already removed (0x432450).
    for (const auto &d : room_.drivers)
        if (d.peer == peer && d.active)
            line(d.identity.name + " has left the game!");
    if (phase() == Phase::lobby) {
        std::erase_if(room_.peers, [=](const Peer &p) { return p.id == peer; });
        std::erase_if(room_.drivers, [=](const Driver &d) { return d.peer == peer; });
        revise();
    } else if (phase() == Phase::loading || phase() == Phase::settling ||
               std::ranges::any_of(channels_,
                                   [](const auto &kv) { return kv.second.vote.has_value(); })) {
        leave(reason == Reason::left ? Reason::disconnected : reason);
        return;
    } else {
        std::ranges::find(room_.peers, peer, &Peer::id)->connected = false;
        for (auto &d : room_.drivers)
            if (d.peer == peer) {
                d.surrendered = true;
                // Preserve stable race rows after shopping starts. A peer
                // leaving before a purchase gets an inert default model.
                if (!d.car)
                    d.car.emplace();
            }
        if (phase() == Phase::racing)
            all(Phase::paused);
        if (phase() == Phase::paused)
            verify();
        if (phase() == Phase::waiting)
            stage();
    }
    publish();
}

void Session::lost(PeerId link, Reason reason) {
    if (status_ == Phase::closed || status_ == Phase::browsing)
        return;
    if (hosting())
        drop(link, reason);
    else if (link == host_id)
        close(reason);
}

void Session::update(std::uint64_t ms) {
    now_ = std::max(ms, now_);
    if (status_ == Phase::closed || status_ == Phase::browsing)
        return;
    const auto limit = phase() == Phase::loading ? loading_timeout_ms : timeout_ms;
    for (auto it = channels_.begin(); it != channels_.end();) {
        const auto &[peer, ch] = *it++;
        if (peer == id_)
            continue;
        if (now_ - ch.last_rx >= limit) {
            lost(peer, Reason::timeout);
            if (status_ == Phase::closed)
                return;
        } else if (now_ - last_ping_ >= heartbeat_ms && id_)
            send(peer, Ping{});
    }
    if (now_ - last_ping_ >= heartbeat_ms)
        last_ping_ = now_;
    // A guest that answers but cannot play any more must not hold the
    // others: the host stops at the same backlog.
    if (hosting() && phase() == Phase::racing) {
        for (auto it = channels_.begin(); it != channels_.end();) {
            const auto &[peer, ch] = *it++;
            const auto played = stats_.verified + ticks_per_input * ch.checks.size();
            if (peer != id_ && !ch.vote && stats_.published >= played + backlog) {
                lost(peer, Reason::timeout);
                if (status_ == Phase::closed)
                    return;
            }
        }
    }
    if (!watching(phase()) || now_ - progress_ < limit)
        return;
    // A final check or ping can trail the last committed tick. Give the
    // silent guest its own disconnect deadline so a few milliseconds of
    // skew cannot change pause-and-retire into a whole-session abort.
    if (hosting() && phase() == Phase::racing && now_ - progress_ < limit + heartbeat_ms) {
        for (const auto &[peer, ch] : channels_)
            if (peer != id_ && now_ - ch.last_rx >= limit - heartbeat_ms)
                return;
    }
    leave(Reason::timeout);
}

} // namespace mcr::lan

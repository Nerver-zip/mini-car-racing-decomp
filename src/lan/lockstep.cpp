#include "mcr/lan/session.hpp"

#include "mcr/lan/digest.hpp"

#include <algorithm>

namespace mcr::lan {
namespace {
bool owned(const Room &room, PeerId peer, const Commands &commands) noexcept {
    for (std::size_t i = 0; i < commands.size(); ++i) {
        if (commands[i].empty())
            continue;
        if (!valid(commands[i]) || i >= room.drivers.size() ||
            room.drivers[i].peer != peer || !room.drivers[i].active)
            return false;
    }
    return true;
}

Digest freeze(const Room &room, std::uint32_t round, Digest simulation) {
    Hash hash;
    hash.add(round);
    hash.add(simulation);
    for (auto b : encode_setup(room))
        hash.add(b);
    return hash.value();
}

Digest receipt(const Settlement &result) {
    Hash hash;
    hash.add(result.ledger);
    hash.add(result.terminal);
    for (const auto &a : result.humans) {
        hash.add(a.driver);
        hash.add(a.credits);
        hash.add(a.points);
        hash.add(a.active);
    }
    return hash.value();
}
} // namespace

void Session::begin_round() {
    ++round_;
    progress_ = now_;
    stats_ = {};
    windows_.clear();
    proposal_.reset();
    terminal_ = false;
    for (auto &[id, ch] : channels_) {
        ch.inputs.clear();
        ch.checks.clear();
        ch.vote.reset();
        ch.setup.reset();
    }
}

bool Session::accept(PeerId sender, const Payload &payload) {
    if (const auto *r = std::get_if<Request>(&payload))
        return apply(sender, *r);
    if (const auto *s = std::get_if<Loaded>(&payload))
        return collect(sender, *s);
    if (const auto *i = std::get_if<Input>(&payload))
        return collect(sender, *i);
    if (const auto *c = std::get_if<Check>(&payload))
        return collect(sender, *c);
    if (const auto *v = std::get_if<Vote>(&payload))
        return collect(sender, *v);
    return false;
}

bool Session::loaded(Digest setup) {
    if (phase() != Phase::loading || channels_.at(host_id).setup)
        return false;
    Loaded ready{freeze(room_, round_, setup)};
    if (hosting())
        return collect(id_, ready);
    channels_.at(host_id).setup = ready.setup;
    send(host_id, ready);
    return true;
}

bool Session::collect(PeerId peer, Loaded ready) {
    auto &slot = channels_.at(peer).setup;
    if (phase() != Phase::loading || slot)
        return false;
    slot = ready.setup;
    for (auto &[id, ch] : channels_) {
        if (!ch.setup)
            return true;
        if (*ch.setup != ready.setup) {
            leave(Reason::setup_mismatch);
            return false;
        }
    }
    all(Phase::racing);
    publish();
    return true;
}

bool Session::needs_input() const noexcept {
    return phase() == Phase::racing && stats_.offered < stats_.consumed + lead;
}

bool Session::submit(Commands commands) {
    if (!needs_input() || !owned(room_, id_, commands))
        return false;
    const Input input{stats_.offered, commands};
    if (hosting()) {
        if (!collect(id_, input))
            return false;
    } else {
        channels_.at(host_id).inputs.push_back(input);
        send(host_id, input);
    }
    stats_.offered += ticks_per_input;
    return true;
}

bool Session::collect(PeerId peer, const Input &input) {
    if (phase() != Phase::racing && phase() != Phase::paused && phase() != Phase::settling)
        return false;
    auto &ch = channels_.at(peer);
    if (ch.vote || !owned(room_, peer, input.commands) ||
        input.tick != stats_.published + ticks_per_input * ch.inputs.size() ||
        ch.inputs.size() >= lead / ticks_per_input)
        return false;
    ch.inputs.push_back(input);
    distribute();
    return true;
}

void Session::distribute() {
    // No clocks in this decision. Every connected peer remains a verifier.
    // A disconnected seat has an explicit retirement bit.
    while (phase() == Phase::racing && stats_.published < stats_.verified + 2 * lead) {
        if (std::ranges::any_of(channels_, [](const auto &kv) {
                return kv.second.vote || kv.second.inputs.empty();
            }))
            return;
        Bundle bundle;
        bundle.input.tick = stats_.published;
        for (std::size_t i = 0; i < room_.drivers.size(); ++i) {
            const auto &d = room_.drivers[i];
            if (d.surrendered || !d.active || !room_.connected(d.peer))
                bundle.surrendered |= static_cast<std::uint8_t>(1U << i);
            else
                bundle.input.commands[i] = channels_.at(d.peer).inputs.front().commands[i];
        }
        for (auto &[peer, ch] : channels_) {
            ch.inputs.pop_front();
            if (peer != id_)
                send(peer, bundle);
        }
        if (!deliver(bundle)) {
            leave(Reason::desync);
            return;
        }
    }
}

bool Session::deliver(const Bundle &bundle) {
    if ((phase() != Phase::racing && phase() != Phase::settling) ||
        bundle.input.tick != stats_.published ||
        stats_.published >= stats_.offered + (hosting() ? ticks_per_input : 0) ||
        (bundle.surrendered >> room_.drivers.size()))
        return false;
    for (std::size_t i = 0; i < bundle.input.commands.size(); ++i) {
        if (i >= room_.drivers.size()) {
            if (!bundle.input.commands[i].empty())
                return false;
            continue;
        }
        const auto &d = room_.drivers[i];
        const bool retired = (bundle.surrendered & (1U << i)) != 0;
        if (retired != (d.surrendered || !d.active || !room_.connected(d.peer)) ||
            (retired && !bundle.input.commands[i].empty()))
            return false;
        if (!hosting() && d.peer == id_ && !retired) {
            const auto &queued = channels_.at(host_id).inputs;
            if (queued.empty() || queued.front().commands[i] != bundle.input.commands[i]) {
                stats_.mismatch = bundle.input.tick;
                leave(Reason::desync);
                return false;
            }
        }
    }
    if (!hosting())
        channels_.at(host_id).inputs.pop_front();
    windows_.push_back(bundle);
    stats_.published += ticks_per_input;
    stats_.peak_windows = std::max(stats_.peak_windows, windows_.size());
    return true;
}

const Bundle *Session::window() const noexcept {
    // Pause follows a prefix of ordered bundles on every stream. Drain
    // that same prefix before opening the dialog, even on a slow machine.
    if (windows_.empty() || proposal_)
        return nullptr;
    return phase() == Phase::racing || phase() == Phase::paused ? &windows_.front() : nullptr;
}

bool Session::commit(std::array<Digest, ticks_per_input> hashes) {
    if (!window())
        return false;
    Check check{stats_.consumed, hashes};
    stats_.consumed += ticks_per_input;
    windows_.pop_front();
    progress_ = now_;
    if (hosting())
        return collect(id_, check);
    send(host_id, check);
    return true;
}

bool Session::collect(PeerId peer, const Check &check) {
    if (phase() != Phase::racing && phase() != Phase::paused && phase() != Phase::settling)
        return false;
    auto &ch = channels_.at(peer);
    if (ch.vote || check.tick != stats_.verified + ticks_per_input * ch.checks.size() ||
        check.tick >= stats_.published)
        return false;
    ch.checks.push_back(check);
    verify();
    return phase() != Phase::closed;
}

void Session::verify() {
    while (!channels_.empty() && std::ranges::all_of(channels_, [](const auto &kv) {
        return !kv.second.checks.empty();
    })) {
        const auto &expected = channels_.at(host_id).checks.front();
        for (std::uint32_t i = 0; i < ticks_per_input; ++i) {
            for (auto &[id, ch] : channels_) {
                if (ch.checks.front().hashes[i] != expected.hashes[i]) {
                    stats_.mismatch = stats_.verified + i;
                    leave(Reason::desync);
                    return;
                }
            }
        }
        for (auto &[id, ch] : channels_)
            ch.checks.pop_front();
        stats_.verified += ticks_per_input;
    }
    distribute();
}

bool Session::finish(Settlement result) {
    if ((phase() != Phase::racing && phase() != Phase::paused) || !stats_.consumed || proposal_ ||
        result.humans.size() != room_.drivers.size())
        return false;
    for (std::size_t i = 0; i < result.humans.size(); ++i) {
        const auto &a = result.humans[i];
        if (a.driver != room_.drivers[i].id || a.credits < 0 || a.credits > 100000000)
            return false;
    }
    const Vote vote{stats_.consumed, receipt(result)};
    proposal_ = std::move(result);
    progress_ = now_;
    if (hosting())
        return collect(id_, vote);
    send(host_id, vote);
    return true;
}

bool Session::collect(PeerId peer, Vote vote) {
    auto &ch = channels_.at(peer);
    if ((phase() != Phase::racing && phase() != Phase::settling && phase() != Phase::paused) ||
        ch.vote || !vote.tick || vote.tick != stats_.verified + ticks_per_input * ch.checks.size())
        return false;
    ch.vote = vote;
    // A peer can have reached the finish in an already published
    // window just as a pause arrives. Let the others consume that
    // window instead of waiting for Ready from a finished peer.
    if (phase() == Phase::paused) {
        all(Phase::racing);
        publish();
    }
    for (const auto &[id, other] : channels_) {
        if (!other.vote)
            return true;
        if (other.vote->tick != vote.tick || other.vote->ledger != vote.ledger) {
            leave(Reason::settlement_mismatch);
            return false;
        }
    }
    if (!proposal_ || stats_.verified != vote.tick) {
        leave(Reason::settlement_mismatch);
        return false;
    }
    settle();
    return true;
}

void Session::settle() {
    room_.chat.clear();
    disqualified_.clear();
    for (std::size_t i = 0; i < room_.drivers.size(); ++i) {
        auto &d = room_.drivers[i];
        const auto &a = proposal_->humans[i];
        // Caption 0x163 at 0x419d00 on every peer that keeps a seat.
        if (d.active && !a.active) {
            line(d.identity.name + " could not qualify!");
            disqualified_.push_back(i);
        }
        d.credits = a.credits;
        d.points = a.points;
        d.active = a.active;
    }
    terminal_ = proposal_->terminal;
    proposal_.reset();
    windows_.clear();
    for (auto &[id, ch] : channels_)
        ch.vote.reset();
    all(Phase::results);
    revise();
    publish();
}

} // namespace mcr::lan

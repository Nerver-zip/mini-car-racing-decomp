#pragma once

#include "lan_socket.hpp"

#include <algorithm>
#include <array>

namespace mcr::platform::detail {

using namespace mcr::lan;
using net::Socket;

// At most 8 KiB read, 64 frames dispatched and 16 KiB written per pass.
// The adapter never waits on a socket. Leave a stalled writer only a small,
// bounded backlog before treating the peer as disconnected.
struct Stream {
    Socket socket;
    Framer incoming;
    Bytes pending;
    std::uint64_t since;
    bool connecting{};
    bool closing{};
    bool admitted{};

    explicit Stream(Socket s, bool dialing = false)
        : socket(std::move(s)), since(net::now_ms()), connecting(dialing) {}

    Reason connected(std::uint64_t now) {
        if (!admitted && now >= since && now - since >= LanEndpoint::connect_ms)
            return Reason::timeout;
        if (!connecting)
            return Reason::none;
        switch (net::connect_poll(socket)) {
        case net::Progress::pending:
            return Reason::none;
        case net::Progress::failed:
            return Reason::unavailable;
        case net::Progress::done:
            connecting = false;
            return Reason::none;
        }
        return Reason::unavailable;
    }

    Reason enqueue(const Message &m, NetworkStats &stats) {
        Bytes bytes = encode(m);
        if (bytes.empty())
            return Reason::malformed;
        if (pending.size() + bytes.size() > LanEndpoint::max_backlog)
            return Reason::overloaded;
        pending.insert(pending.end(), bytes.begin(), bytes.end());
        stats.backlog = std::max(stats.backlog, pending.size());
        if (std::holds_alternative<Bye>(m.payload))
            closing = true;
        return Reason::none;
    }

    Reason flush(NetworkStats &stats) {
        if (pending.empty() || connecting)
            return Reason::none;
        const auto n = net::send_stream(
            socket, std::span(pending).first(std::min<std::size_t>(pending.size(), 16384)));
        if (n == net::would_block)
            return Reason::none;
        if (n < 0)
            return Reason::disconnected;
        pending.erase(pending.begin(), pending.begin() + n);
        stats.sent += static_cast<std::size_t>(n);
        return Reason::none;
    }

    Reason read(Session &session, PeerId id, NetworkStats &stats) {
        if (closing || connecting)
            return Reason::none;
        std::array<std::uint8_t, 8192> buf;
        if (!incoming.pending() || !deferred_) {
            const auto n = net::receive_stream(socket, buf);
            if (n == 0)
                return incoming.pending() ? Reason::malformed : Reason::disconnected;
            if (n == net::failed)
                return Reason::disconnected;
            if (n > 0) {
                stats.received += static_cast<std::size_t>(n);
                if (!incoming.append(std::span{buf}.first(static_cast<std::size_t>(n))))
                    return incoming.error();
            }
        }
        deferred_ = false;
        for (int i = 0; i < 64; ++i) {
            const auto m = incoming.take();
            if (!m)
                return incoming.error();
            if (session.hosting() && !admitted && !std::holds_alternative<Hello>(m->payload))
                return Reason::malformed;
            const bool accepted = session.receive(id, *m);
            if (!accepted) {
                ++stats.rejected;
                // A stale request can race an options update. Its sequence
                // was consumed but the session must remain usable.
                if (session.hosting() && std::holds_alternative<Request>(m->payload) && admitted)
                    continue;
                if (session.hosting() && std::holds_alternative<Hello>(m->payload) && !admitted) {
                    closing = true;
                    return Reason::none;
                }
                if (session.hosting() && std::holds_alternative<Ping>(m->payload) &&
                    m->round < session.round())
                    continue;
                return Reason::malformed;
            }
            admitted = true;
            if (std::holds_alternative<Bye>(m->payload) || session.phase() == Phase::closed) {
                closing = true;
                return Reason::none;
            }
        }
        deferred_ = incoming.pending();
        return Reason::none;
    }

  private:
    bool deferred_{};
};

} // namespace mcr::platform::detail

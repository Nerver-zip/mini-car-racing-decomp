#include "lan_stream.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <thread>

// The LAN endpoint shared by Linux and Windows. Platform differences live
// in the socket primitives (lan_socket.hpp); the session, discovery,
// admission and stream handling below are identical on every platform.
namespace mcr::platform {
namespace {

using namespace mcr::lan;
using detail::Stream;
using net::Ip;
using net::Socket;

} // namespace

std::vector<LanInterface> lan_interfaces() {
    std::vector<LanInterface> result;
    for (auto &r : net::routes())
        result.push_back(r.interface);
    return result;
}

Generation new_lan_generation() {
    return (Generation{net::random_word()} << 32) | net::random_word();
}

struct LanEndpoint::Impl {
    Session &session;
    Directory directory;
    net::Route route;
    Socket browser;
    Socket responder;
    Socket listener;
    std::map<PeerId, Stream> streams;
    // Streams whose Bye is sent: half-closed, read until the peer closes.
    // Closing a socket with unread input resets the connection, and a
    // reset can discard the Bye before the peer has read it.
    struct Draining {
        Socket socket;
        std::uint64_t until;
    };
    std::vector<Draining> draining;
    static constexpr std::uint64_t linger_ms = 500;
    PeerId next_peer{host_id + 1};
    Reason error{};
    NetworkStats stats;
    std::uint16_t port{};

    explicit Impl(Session &s) : session(s), directory(s.compatibility()) {}

    bool fail(Reason why) {
        error = why;
        return false;
    }

    void cleanup() {
        browser.reset();
        responder.reset();
        listener.reset();
        streams.clear();
        // draining outlives a closed session: pump() and stop() finish it.
        directory = Directory(session.compatibility());
    }

    void retire(Stream &stream) {
        net::shutdown_send(stream.socket);
        draining.push_back({std::move(stream.socket), net::now_ms() + linger_ms});
    }

    // Read and discard what each half-closed peer still sends; release the
    // socket at its orderly close, an error or the deadline.
    void drain() {
        std::array<std::uint8_t, 4096> scratch;
        const auto now = net::now_ms();
        std::erase_if(draining, [&](const Draining &d) {
            for (;;) {
                const auto n = net::receive_stream(d.socket, scratch);
                if (n == net::would_block)
                    return now >= d.until;
                if (n <= 0)
                    return true;
            }
        });
    }

    void datagram(const Socket &s, Ip to, std::uint16_t to_port, const Message &message) {
        const auto bytes = encode(message);
        if (bytes.empty())
            return;
        const auto n = net::send_datagram(s, to, to_port, bytes);
        if (n > 0) {
            stats.sent += static_cast<std::size_t>(n);
            ++stats.datagrams;
        }
    }

    void advertise(Ip to, std::uint16_t to_port, const Message &m) {
        auto *query = std::get_if<Query>(&m.payload);
        if (!query || !query->nonce || m.sequence || m.session || m.round || m.sender ||
            session.phase() != Phase::lobby)
            return;
        const auto &room = session.room();
        Listing listing{query->nonce,
                        session.compatibility(),
                        room.drivers.front().identity.name,
                        room.settings.mode,
                        static_cast<std::uint8_t>(room.drivers.size()),
                        listener.port()};
        datagram(responder, to, to_port,
                 Message{session.generation(), 0, host_id, 0, std::move(listing)});
    }

    void discovery(std::uint64_t now) {
        const auto &udp = session.hosting() ? responder : browser;
        if (!udp.open())
            return;
        if (!session.hosting()) {
            if (auto request = directory.query(now, net::random_word()))
                for (const auto to : net::query_destinations(route))
                    datagram(udp, to, port, *request);
        }
        for (int i = 0; i < 16; ++i) {
            std::array<std::uint8_t, 128> bytes;
            const auto received = net::receive_datagram(udp, bytes);
            if (!received)
                break;
            stats.received += received->size;
            ++stats.datagrams;
            if (received->truncated || !route.accepts(received->from) || !received->interface)
                continue;
            // A unicast reply from our own IP can arrive via the local
            // routing table, even when the chosen address belongs to Ethernet.
            if (*received->interface != route.index &&
                (session.hosting() || route.local != received->from))
                continue;
            auto m = decode(std::span{bytes}.first(received->size));
            if (!m) {
                ++stats.rejected;
                continue;
            }
            if (session.hosting())
                advertise(received->from, received->from_port, *m);
            else if (received->from_port == port &&
                     !directory.update(now, net::ip_text(received->from), *m))
                ++stats.rejected;
        }
    }

    void accept_clients() {
        if (!listener.open())
            return;
        for (int i = 0; i < 4 && streams.size() < 12; ++i) {
            Ip from{};
            Socket s = net::accept_from(listener, from);
            if (!s.open())
                break;
            if (!route.accepts(from) || !net::enable_no_delay(s))
                continue;
            streams.try_emplace(next_peer++, std::move(s));
        }
    }

    void send_pending() {
        while (auto out = session.poll()) {
            auto i = streams.find(out->to);
            if (i == streams.end())
                continue;
            const auto why = i->second.enqueue(out->message, stats);
            if (why == Reason::none)
                continue;
            streams.erase(i);
            session.lost(out->to, why);
        }
        for (auto it = streams.begin(); it != streams.end();) {
            auto &[id, stream] = *it;
            const auto why = stream.flush(stats);
            if (why != Reason::none || (stream.closing && stream.pending.empty())) {
                if (why != Reason::none)
                    session.lost(id, why);
                else
                    retire(stream);
                it = streams.erase(it);
            } else
                ++it;
        }
    }

    void pump() {
        drain();
        const auto now = net::now_ms();
        session.update(now);
        if (session.phase() != Phase::closed) {
            discovery(now);
            accept_clients();
            for (auto &[id, stream] : streams) {
                auto why = stream.connected(now);
                if (why == Reason::none)
                    why = stream.read(session, id, stats);
                if (why != Reason::none && session.phase() != Phase::closed) {
                    stream.closing = true;
                    stream.pending.clear();
                    session.lost(id, why);
                }
                if (session.phase() == Phase::closed)
                    break;
            }
        }
        send_pending();
        if (session.phase() == Phase::closed) {
            error = session.reason();
            cleanup();
        } else if (session.hosting() && session.phase() != Phase::lobby) {
            responder.reset();
            listener.reset();
        }
    }
};

LanEndpoint::LanEndpoint(Session &s) : impl_(std::make_unique<Impl>(s)) {}
LanEndpoint::~LanEndpoint() = default;

bool LanEndpoint::browse(const LanInterface &interface, std::uint16_t port) {
    auto &net = *impl_;
    stop();
    net.session.reset();
    net.session.update(net::now_ms());
    net.error = Reason::none;
    net.stats = {};
    const auto candidates = net::routes();
    auto it = std::ranges::find(candidates, interface, &net::Route::interface);
    if (it == candidates.end())
        return net.fail(Reason::unavailable);
    net.route = *it;
    auto s = net::make_socket(net::Kind::datagram);
    if (!s.open() || !net::enable_broadcast(s) || !net::enable_packet_info(s) ||
        !net::bind_to(s, it->local, 0))
        return net.fail(Reason::unavailable);
    net.browser = std::move(s);
    net.port = port;
    return true;
}

bool LanEndpoint::create(Generation id, std::uint32_t seed, const std::vector<Seat> &seats,
                         std::uint16_t tcp_port) {
    auto &net = *impl_;
    if (!net.browser.open() || net.session.phase() != Phase::browsing)
        return false;
    auto udp = net::make_socket(net::Kind::datagram);
    auto tcp = net::make_socket(net::Kind::stream);
    if (!udp.open() || !tcp.open() || !net::enable_reuse(udp) || !net::enable_packet_info(udp) ||
        !net::bind_discovery(udp, net.route, net.port) ||
        !net::bind_to(tcp, net.route.local, tcp_port) || !net::listen_on(tcp, 12))
        return net.fail(Reason::unavailable);
    if (!net.session.host(id, seed, seats))
        return net.fail(Reason::malformed);
    net.port = udp.port();
    net.browser.reset();
    net.responder = std::move(udp);
    net.listener = std::move(tcp);
    net.directory = Directory(net.session.compatibility());
    net.error = Reason::none;
    return true;
}

bool LanEndpoint::join(Generation id, const std::vector<Seat> &seats) {
    auto &net = *impl_;
    if (!net.browser.open() || net.session.phase() != Phase::browsing)
        return false;
    const auto *game = net.directory.game(id);
    if (!game || net::now_ms() - game->seen >= Directory::expiry_ms)
        return net.fail(Reason::unavailable);
    if (game->problem != Reason::none)
        return net.fail(game->problem);
    if (game->info.humans + seats.size() > max_drivers)
        return net.fail(Reason::full);
    const auto ip = net::parse_ip(game->address);
    if (!ip || !net.route.accepts(*ip))
        return net.fail(Reason::unavailable);
    auto s = net::make_socket(net::Kind::stream);
    if (!s.open() || !net::enable_no_delay(s) || !net::bind_to(s, net.route.local, 0))
        return net.fail(Reason::unavailable);
    if (net::connect_start(s, *ip, game->info.port) == net::Progress::failed)
        return net.fail(Reason::unavailable);
    if (!net.session.join(id, seats))
        return net.fail(Reason::malformed);
    net.browser.reset();
    net.streams.try_emplace(host_id, std::move(s), true);
    net.directory = Directory(net.session.compatibility());
    net.error = Reason::none;
    return true;
}

void LanEndpoint::pump() { impl_->pump(); }

void LanEndpoint::stop(Reason reason) {
    auto &net = *impl_;
    net.session.leave(reason);
    net.send_pending();
    // Let each peer read the Bye and close first (bounded by linger_ms).
    while (!net.draining.empty()) {
        net.drain();
        if (!net.draining.empty())
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    net.cleanup();
}

const Directory &LanEndpoint::directory() const noexcept { return impl_->directory; }
Reason LanEndpoint::problem() const noexcept { return impl_->error; }

NetworkStats LanEndpoint::stats() const noexcept {
    NetworkStats result = impl_->stats;
    result.sockets = impl_->browser.open() + impl_->responder.open() + impl_->listener.open() +
                     impl_->streams.size();
    return result;
}

std::uint16_t LanEndpoint::port() const noexcept { return impl_->port; }
std::uint16_t LanEndpoint::game_port() const noexcept { return impl_->listener.port(); }

} // namespace mcr::platform

#include "lan_stream.hpp"

#include <algorithm>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#include <random>

namespace mcr::platform {
namespace {

using namespace linux_lan;

struct Route {
    LanInterface interface;
    in_addr local{};
    in_addr mask{};
    in_addr broadcast{};
    unsigned index{};

    bool accepts(in_addr source) const noexcept {
        return source.s_addr && source.s_addr != broadcast.s_addr &&
               ((source.s_addr ^ local.s_addr) & mask.s_addr) == 0;
    }
};

std::string ip_text(in_addr ip) {
    std::array<char, INET_ADDRSTRLEN> s{};
    return ::inet_ntop(AF_INET, &ip, s.data(), s.size()) ? std::string(s.data()) : std::string{};
}

std::vector<Route> routes() {
    ifaddrs *start{};
    if (::getifaddrs(&start))
        return {};
    const std::unique_ptr<ifaddrs, decltype(&::freeifaddrs)> guard(start, ::freeifaddrs);
    std::vector<Route> result;
    for (auto *i = start; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !i->ifa_netmask ||
            !(i->ifa_flags & IFF_UP) || !(i->ifa_flags & (IFF_LOOPBACK | IFF_BROADCAST)))
            continue;
        const auto index = ::if_nametoindex(i->ifa_name);
        const auto ip = reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr;
        const auto mask = reinterpret_cast<sockaddr_in *>(i->ifa_netmask)->sin_addr;
        if (!index || !ip.s_addr || !mask.s_addr || ntohl(~mask.s_addr) < 3)
            continue;
        const in_addr broadcast{ip.s_addr | ~mask.s_addr};
        result.push_back({{i->ifa_name, ip_text(ip), bool(i->ifa_flags & IFF_LOOPBACK)},
                          ip,
                          mask,
                          broadcast,
                          index});
    }
    std::ranges::stable_sort(result, {}, [](const auto &r) { return r.interface.loopback; });
    return result;
}

std::uint32_t random_word() {
    static thread_local std::mt19937 rng(std::random_device{}());
    auto n = static_cast<std::uint32_t>(rng());
    return n ? n : 1;
}

} // namespace

std::vector<LanInterface> lan_interfaces() {
    std::vector<LanInterface> result;
    for (auto &r : routes())
        result.push_back(r.interface);
    return result;
}

Generation new_lan_generation() { return (Generation{random_word()} << 32) | random_word(); }

struct LanEndpoint::Impl {
    Session &session;
    Directory directory;
    Route route;
    Socket browser;
    Socket responder;
    Socket listener;
    std::map<PeerId, Stream> streams;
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
        directory = Directory(session.compatibility());
    }

    void datagram(const Socket &s, const sockaddr_in &to, const Message &message) {
        const auto bytes = encode(message);
        if (bytes.empty())
            return;
        const auto n = ::sendto(s.get(), bytes.data(), bytes.size(), MSG_NOSIGNAL,
                                reinterpret_cast<const sockaddr *>(&to), sizeof(to));
        if (n > 0) {
            stats.sent += static_cast<std::size_t>(n);
            ++stats.datagrams;
        }
    }

    void advertise(const sockaddr_in &to, const Message &m) {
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
        datagram(responder, to, Message{session.generation(), 0, host_id, 0, std::move(listing)});
    }

    void discovery(std::uint64_t now) {
        const auto &udp = session.hosting() ? responder : browser;
        if (!udp.open())
            return;
        if (!session.hosting()) {
            if (auto request = directory.query(now, random_word()))
                datagram(udp, address(route.broadcast, port), *request);
        }
        for (int i = 0; i < 16; ++i) {
            std::array<std::uint8_t, 128> bytes;
            sockaddr_in from{};
            iovec payload{bytes.data(), bytes.size()};
            alignas(cmsghdr) std::array<std::byte, CMSG_SPACE(sizeof(in_pktinfo))> data{};
            msghdr message{};
            message.msg_name = &from;
            message.msg_namelen = sizeof(from);
            message.msg_iov = &payload;
            message.msg_iovlen = 1;
            message.msg_control = data.data();
            message.msg_controllen = data.size();
            auto n = ::recvmsg(udp.get(), &message, 0);
            if (n < 0)
                break;
            stats.received += static_cast<std::size_t>(n);
            ++stats.datagrams;
            if (message.msg_flags & (MSG_TRUNC | MSG_CTRUNC) || !route.accepts(from.sin_addr))
                continue;
            auto *info = CMSG_FIRSTHDR(&message);
            if (!info || info->cmsg_level != IPPROTO_IP || info->cmsg_type != IP_PKTINFO ||
                info->cmsg_len < CMSG_LEN(sizeof(in_pktinfo)))
                continue;
            in_pktinfo packet{};
            std::memcpy(&packet, CMSG_DATA(info), sizeof(packet));
            // A unicast reply from our own IP can arrive via the local
            // routing table, even when the chosen address belongs to Ethernet.
            if (static_cast<unsigned>(packet.ipi_ifindex) != route.index &&
                (session.hosting() || route.local.s_addr != from.sin_addr.s_addr))
                continue;
            auto m = decode(std::span{bytes}.first(static_cast<std::size_t>(n)));
            if (!m) {
                ++stats.rejected;
                continue;
            }
            if (session.hosting())
                advertise(from, *m);
            else if (ntohs(from.sin_port) == port &&
                     !directory.update(now, ip_text(from.sin_addr), *m))
                ++stats.rejected;
        }
    }

    void accept_clients() {
        if (!listener.open())
            return;
        for (int i = 0; i < 4 && streams.size() < 12; ++i) {
            sockaddr_in from{};
            socklen_t size = sizeof(from);
            Socket s(::accept4(listener.get(), reinterpret_cast<sockaddr *>(&from), &size,
                               SOCK_CLOEXEC | SOCK_NONBLOCK));
            if (!s.open())
                break;
            if (!route.accepts(from.sin_addr) || !s.enable(IPPROTO_TCP, TCP_NODELAY))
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
                it = streams.erase(it);
            } else
                ++it;
        }
    }

    void pump() {
        const auto now = now_ms();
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
    net.session.update(now_ms());
    net.error = Reason::none;
    net.stats = {};
    const auto candidates = routes();
    auto it = std::ranges::find(candidates, interface, &Route::interface);
    if (it == candidates.end())
        return net.fail(Reason::unavailable);
    net.route = *it;
    auto s = make_socket(SOCK_DGRAM);
    if (!s.open() || !s.enable(SOL_SOCKET, SO_BROADCAST) || !s.enable(IPPROTO_IP, IP_PKTINFO) ||
        !bind_to(s, it->local, 0))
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
    auto udp = make_socket(SOCK_DGRAM);
    auto tcp = make_socket(SOCK_STREAM);
    if (!udp.open() || !tcp.open() || !udp.enable(SOL_SOCKET, SO_REUSEADDR) ||
        !udp.enable(IPPROTO_IP, IP_PKTINFO) || !bind_to(udp, net.route.broadcast, net.port) ||
        !bind_to(tcp, net.route.local, tcp_port) || ::listen(tcp.get(), 12))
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
    if (!game || now_ms() - game->seen >= Directory::expiry_ms)
        return net.fail(Reason::unavailable);
    if (game->problem != Reason::none)
        return net.fail(game->problem);
    if (game->info.humans + seats.size() > max_drivers)
        return net.fail(Reason::full);
    in_addr ip{};
    if (::inet_pton(AF_INET, game->address.c_str(), &ip) != 1 || !net.route.accepts(ip))
        return net.fail(Reason::unavailable);
    auto s = make_socket(SOCK_STREAM);
    if (!s.open() || !s.enable(IPPROTO_TCP, TCP_NODELAY) || !bind_to(s, net.route.local, 0))
        return net.fail(Reason::unavailable);
    const auto to = address(ip, game->info.port);
    if (::connect(s.get(), reinterpret_cast<const sockaddr *>(&to), sizeof(to)) != 0 &&
        errno != EINPROGRESS)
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

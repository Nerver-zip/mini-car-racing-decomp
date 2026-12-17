#include "lan_socket.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <ifaddrs.h>
#include <memory>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <random>
#include <sys/socket.h>
#include <unistd.h>

namespace mcr::platform::net {
namespace {

in_addr to_addr(Ip ip) { return in_addr{htonl(ip)}; }
Ip from_addr(in_addr a) { return ntohl(a.s_addr); }

sockaddr_in address(Ip ip, std::uint16_t port) {
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_port = htons(port);
    result.sin_addr = to_addr(ip);
    return result;
}

int fd(const Socket &s) { return static_cast<int>(s.get()); }

bool enable(const Socket &s, int level, int flag) {
    int one = 1;
    return ::setsockopt(fd(s), level, flag, &one, sizeof(one)) == 0;
}

bool retry() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

} // namespace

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
        const auto ip = from_addr(reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr);
        const auto mask = from_addr(reinterpret_cast<sockaddr_in *>(i->ifa_netmask)->sin_addr);
        if (!index || !ip || !mask || ~mask < 3)
            continue;
        result.push_back({{i->ifa_name, ip_text(ip), bool(i->ifa_flags & IFF_LOOPBACK)},
                          ip,
                          mask,
                          ip | ~mask,
                          index});
    }
    std::ranges::stable_sort(result, {}, [](const auto &r) { return r.interface.loopback; });
    return result;
}

std::string ip_text(Ip ip) {
    std::array<char, INET_ADDRSTRLEN> s{};
    const auto a = to_addr(ip);
    return ::inet_ntop(AF_INET, &a, s.data(), s.size()) ? std::string(s.data()) : std::string{};
}

std::optional<Ip> parse_ip(const std::string &text) {
    in_addr a{};
    if (::inet_pton(AF_INET, text.c_str(), &a) != 1)
        return std::nullopt;
    return from_addr(a);
}

std::uint64_t now_ms() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::uint32_t random_word() {
    static thread_local std::mt19937 rng(std::random_device{}());
    auto n = static_cast<std::uint32_t>(rng());
    return n ? n : 1;
}

void Socket::reset() noexcept {
    if (handle_ != invalid)
        ::close(static_cast<int>(std::exchange(handle_, invalid)));
}

std::uint16_t Socket::port() const noexcept {
    sockaddr_in addr{};
    socklen_t size = sizeof(addr);
    return ::getsockname(static_cast<int>(handle_), reinterpret_cast<sockaddr *>(&addr), &size) ==
                   0
               ? ntohs(addr.sin_port)
               : 0;
}

Socket make_socket(Kind kind) {
    const int type = kind == Kind::datagram ? SOCK_DGRAM : SOCK_STREAM;
    const int handle = ::socket(AF_INET, type | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    return handle < 0 ? Socket{} : Socket(handle);
}

bool enable_broadcast(const Socket &s) { return enable(s, SOL_SOCKET, SO_BROADCAST); }
bool enable_packet_info(const Socket &s) { return enable(s, IPPROTO_IP, IP_PKTINFO); }
bool enable_reuse(const Socket &s) { return enable(s, SOL_SOCKET, SO_REUSEADDR); }
bool enable_no_delay(const Socket &s) { return enable(s, IPPROTO_TCP, TCP_NODELAY); }

bool set_send_buffer(const Socket &s, int bytes) {
    return ::setsockopt(fd(s), SOL_SOCKET, SO_SNDBUF, &bytes, sizeof(bytes)) == 0;
}

bool bind_to(const Socket &s, Ip ip, std::uint16_t port) {
    const auto addr = address(ip, port);
    return ::bind(fd(s), reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) == 0;
}

bool bind_discovery(const Socket &s, const Route &route, std::uint16_t port) {
    return bind_to(s, route.broadcast, port);
}

std::vector<Ip> query_destinations(const Route &route) { return {route.broadcast}; }

bool listen_on(const Socket &s, int backlog) { return ::listen(fd(s), backlog) == 0; }

Socket accept_from(const Socket &listener, Ip &from) {
    sockaddr_in addr{};
    socklen_t size = sizeof(addr);
    const int handle = ::accept4(fd(listener), reinterpret_cast<sockaddr *>(&addr), &size,
                                 SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (handle < 0)
        return {};
    from = from_addr(addr.sin_addr);
    return Socket(handle);
}

Progress connect_start(const Socket &s, Ip ip, std::uint16_t port) {
    const auto to = address(ip, port);
    if (::connect(fd(s), reinterpret_cast<const sockaddr *>(&to), sizeof(to)) == 0)
        return Progress::done;
    return errno == EINPROGRESS ? Progress::pending : Progress::failed;
}

Progress connect_poll(const Socket &s) {
    pollfd p{fd(s), POLLOUT, 0};
    const auto result = ::poll(&p, 1, 0);
    if (result < 0 && errno != EINTR)
        return Progress::failed;
    if (result <= 0)
        return Progress::pending;
    int failure = 0;
    socklen_t length = sizeof(failure);
    if (::getsockopt(fd(s), SOL_SOCKET, SO_ERROR, &failure, &length) != 0 || failure ||
        !(p.revents & POLLOUT))
        return Progress::failed;
    return Progress::done;
}

long send_stream(const Socket &s, std::span<const std::uint8_t> bytes) {
    const auto n = ::send(fd(s), bytes.data(), bytes.size(), MSG_NOSIGNAL);
    if (n < 0)
        return retry() ? would_block : failed;
    return static_cast<long>(n);
}

long receive_stream(const Socket &s, std::span<std::uint8_t> buffer) {
    const auto n = ::recv(fd(s), buffer.data(), buffer.size(), 0);
    if (n < 0)
        return retry() ? would_block : failed;
    return static_cast<long>(n);
}

void shutdown_send(const Socket &s) { (void)::shutdown(fd(s), SHUT_WR); }

long send_datagram(const Socket &s, Ip ip, std::uint16_t port,
                   std::span<const std::uint8_t> bytes) {
    const auto to = address(ip, port);
    const auto n = ::sendto(fd(s), bytes.data(), bytes.size(), MSG_NOSIGNAL,
                            reinterpret_cast<const sockaddr *>(&to), sizeof(to));
    return n < 0 ? failed : static_cast<long>(n);
}

std::optional<Datagram> receive_datagram(const Socket &s, std::span<std::uint8_t> buffer) {
    sockaddr_in from{};
    iovec payload{buffer.data(), buffer.size()};
    alignas(cmsghdr) std::array<std::byte, CMSG_SPACE(sizeof(in_pktinfo))> data{};
    msghdr message{};
    message.msg_name = &from;
    message.msg_namelen = sizeof(from);
    message.msg_iov = &payload;
    message.msg_iovlen = 1;
    message.msg_control = data.data();
    message.msg_controllen = data.size();
    const auto n = ::recvmsg(fd(s), &message, 0);
    if (n < 0)
        return std::nullopt;
    Datagram result;
    result.size = static_cast<std::size_t>(n);
    result.from = from_addr(from.sin_addr);
    result.from_port = ntohs(from.sin_port);
    result.truncated = (message.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) != 0;
    auto *info = CMSG_FIRSTHDR(&message);
    if (info && info->cmsg_level == IPPROTO_IP && info->cmsg_type == IP_PKTINFO &&
        info->cmsg_len >= CMSG_LEN(sizeof(in_pktinfo))) {
        in_pktinfo packet{};
        std::memcpy(&packet, CMSG_DATA(info), sizeof(packet));
        result.interface = static_cast<unsigned>(packet.ipi_ifindex);
    }
    return result;
}

} // namespace mcr::platform::net

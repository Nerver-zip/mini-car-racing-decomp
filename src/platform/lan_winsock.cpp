#include "lan_socket.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <iphlpapi.h>
#include <windows.h>
// objbase.h defines `interface` for COM; the endpoint uses it as a member.
#undef interface

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <random>

// Winsock primitives. Behaviour that differs from POSIX and matters here:
// * The discovery responder binds INADDR_ANY; the shared receive path filters
//   by the IP_PKTINFO interface index, as the POSIX broadcast bind does.
// * A UDP socket reports WSAECONNRESET after an ICMP port-unreachable for an
//   earlier send unless SIO_UDP_CONNRESET is disabled.
// * Non-blocking connect completes through select() write/except sets.
namespace mcr::platform::net {
namespace {

struct Winsock {
    bool ready{};
    Winsock() {
        WSADATA data{};
        ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }
    ~Winsock() {
        if (ready)
            WSACleanup();
    }
};

bool started() {
    static Winsock winsock;
    return winsock.ready;
}

SOCKET raw(const Socket &s) { return static_cast<SOCKET>(s.get()); }

sockaddr_in address(Ip ip, std::uint16_t port) {
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_port = htons(port);
    result.sin_addr.s_addr = htonl(ip);
    return result;
}

bool enable(const Socket &s, int level, int flag) {
    DWORD one = 1;
    return ::setsockopt(raw(s), level, flag, reinterpret_cast<const char *>(&one), sizeof(one)) ==
           0;
}

bool retry() {
    const auto e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINTR || e == WSAEINPROGRESS;
}

bool prepare(SOCKET s) {
    u_long nonblocking = 1;
    return s != INVALID_SOCKET && ::ioctlsocket(s, FIONBIO, &nonblocking) == 0 &&
           SetHandleInformation(reinterpret_cast<HANDLE>(s), HANDLE_FLAG_INHERIT, 0);
}

LPFN_WSARECVMSG receive_message(SOCKET s) {
    LPFN_WSARECVMSG function = nullptr;
    GUID id = WSAID_WSARECVMSG;
    DWORD bytes = 0;
    if (WSAIoctl(s, SIO_GET_EXTENSION_FUNCTION_POINTER, &id, sizeof(id), &function,
                 sizeof(function), &bytes, nullptr, nullptr) != 0)
        return nullptr;
    return function;
}

std::string utf8(const wchar_t *text) {
    if (!text || !*text)
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1)
        return {};
    std::string result(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), n, nullptr, nullptr);
    return result;
}

} // namespace

std::vector<Route> routes() {
    if (!started())
        return {};
    ULONG size = 16 * 1024;
    std::vector<std::byte> buffer;
    ULONG status = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 4 && status == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buffer.resize(size);
        status = GetAdaptersAddresses(
            AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
            nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    }
    if (status != NO_ERROR)
        return {};
    std::vector<Route> result;
    for (auto *a = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()); a; a = a->Next) {
        const bool loopback = a->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
        // POSIX keeps loopback and broadcast-capable links only.
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_PPP ||
            a->IfType == IF_TYPE_TUNNEL || !a->IfIndex)
            continue;
        auto name = utf8(a->FriendlyName);
        if (name.empty())
            name = a->AdapterName ? a->AdapterName : "interface";
        for (auto *u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto *sa = u->Address.lpSockaddr;
            if (!sa || sa->sa_family != AF_INET || u->OnLinkPrefixLength == 0 ||
                u->OnLinkPrefixLength > 30)
                continue;
            const Ip ip = ntohl(reinterpret_cast<const sockaddr_in *>(sa)->sin_addr.s_addr);
            const Ip mask = ~Ip{0} << (32 - u->OnLinkPrefixLength);
            if (!ip)
                continue;
            result.push_back({{name, ip_text(ip), loopback}, ip, mask, ip | ~mask, a->IfIndex});
        }
    }
    std::ranges::stable_sort(result, {}, [](const auto &r) { return r.interface.loopback; });
    return result;
}

std::string ip_text(Ip ip) {
    return std::to_string(ip >> 24) + '.' + std::to_string((ip >> 16) & 255U) + '.' +
           std::to_string((ip >> 8) & 255U) + '.' + std::to_string(ip & 255U);
}

std::optional<Ip> parse_ip(const std::string &text) {
    if (!started())
        return std::nullopt;
    in_addr a{};
    if (::inet_pton(AF_INET, text.c_str(), &a) != 1)
        return std::nullopt;
    return ntohl(a.s_addr);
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
        ::closesocket(static_cast<SOCKET>(std::exchange(handle_, invalid)));
}

std::uint16_t Socket::port() const noexcept {
    sockaddr_in addr{};
    int size = sizeof(addr);
    return ::getsockname(static_cast<SOCKET>(handle_), reinterpret_cast<sockaddr *>(&addr),
                         &size) == 0
               ? ntohs(addr.sin_port)
               : 0;
}

Socket make_socket(Kind kind) {
    if (!started())
        return {};
    const bool udp = kind == Kind::datagram;
    const SOCKET s = WSASocketW(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM,
                                udp ? IPPROTO_UDP : IPPROTO_TCP, nullptr, 0,
                                WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET)
        return {};
    Socket result(static_cast<Socket::Handle>(s));
    if (!prepare(s))
        return {};
    if (udp) {
        BOOL report = FALSE;
        DWORD bytes = 0;
        (void)WSAIoctl(s, SIO_UDP_CONNRESET, &report, sizeof(report), nullptr, 0, &bytes,
                       nullptr, nullptr);
    }
    return result;
}

bool enable_broadcast(const Socket &s) { return enable(s, SOL_SOCKET, SO_BROADCAST); }
bool enable_packet_info(const Socket &s) { return enable(s, IPPROTO_IP, IP_PKTINFO); }
bool enable_reuse(const Socket &s) { return enable(s, SOL_SOCKET, SO_REUSEADDR); }
bool enable_no_delay(const Socket &s) { return enable(s, IPPROTO_TCP, TCP_NODELAY); }

bool set_send_buffer(const Socket &s, int bytes) {
    return ::setsockopt(raw(s), SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char *>(&bytes),
                        sizeof(bytes)) == 0;
}

bool bind_to(const Socket &s, Ip ip, std::uint16_t port) {
    const auto addr = address(ip, port);
    return ::bind(raw(s), reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) == 0;
}

// Bind every interface and let the shared receive path keep only datagrams
// whose IP_PKTINFO interface is the chosen route. Binding the interface
// address would hear its broadcasts on native Windows, but not under Wine,
// and not the loopback broadcast that a POSIX browser sends.
bool bind_discovery(const Socket &s, const Route &, std::uint16_t port) {
    return bind_to(s, 0, port);
}

// Subnet broadcast on real interfaces, as on POSIX. Windows loopback may not
// deliver 127.255.255.255, so also query the local address there; a POSIX
// host on loopback listens on the broadcast address only. A host answers
// each query, and the directory keys duplicates by game generation.
std::vector<Ip> query_destinations(const Route &route) {
    if (route.interface.loopback)
        return {route.broadcast, route.local};
    return {route.broadcast};
}

bool listen_on(const Socket &s, int backlog) { return ::listen(raw(s), backlog) == 0; }

Socket accept_from(const Socket &listener, Ip &from) {
    sockaddr_in addr{};
    int size = sizeof(addr);
    const SOCKET s = ::accept(raw(listener), reinterpret_cast<sockaddr *>(&addr), &size);
    if (s == INVALID_SOCKET)
        return {};
    Socket result(static_cast<Socket::Handle>(s));
    if (!prepare(s))
        return {};
    from = ntohl(addr.sin_addr.s_addr);
    return result;
}

Progress connect_start(const Socket &s, Ip ip, std::uint16_t port) {
    const auto to = address(ip, port);
    if (::connect(raw(s), reinterpret_cast<const sockaddr *>(&to), sizeof(to)) == 0)
        return Progress::done;
    return WSAGetLastError() == WSAEWOULDBLOCK ? Progress::pending : Progress::failed;
}

Progress connect_poll(const Socket &s) {
    fd_set write_set, error_set;
    FD_ZERO(&write_set);
    FD_ZERO(&error_set);
    FD_SET(raw(s), &write_set);
    FD_SET(raw(s), &error_set);
    timeval zero{};
    const int result = ::select(0, nullptr, &write_set, &error_set, &zero);
    if (result == SOCKET_ERROR)
        return Progress::failed;
    if (result == 0)
        return Progress::pending;
    if (FD_ISSET(raw(s), &error_set))
        return Progress::failed;
    int failure = 0;
    int length = sizeof(failure);
    if (::getsockopt(raw(s), SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&failure), &length) !=
            0 ||
        failure)
        return Progress::failed;
    return FD_ISSET(raw(s), &write_set) ? Progress::done : Progress::pending;
}

long send_stream(const Socket &s, std::span<const std::uint8_t> bytes) {
    const int n = ::send(raw(s), reinterpret_cast<const char *>(bytes.data()),
                         static_cast<int>(std::min<std::size_t>(bytes.size(), 1 << 30)), 0);
    if (n == SOCKET_ERROR)
        return retry() ? would_block : failed;
    return n;
}

long receive_stream(const Socket &s, std::span<std::uint8_t> buffer) {
    const int n = ::recv(raw(s), reinterpret_cast<char *>(buffer.data()),
                         static_cast<int>(std::min<std::size_t>(buffer.size(), 1 << 30)), 0);
    if (n == SOCKET_ERROR)
        return retry() ? would_block : failed;
    return n;
}

void shutdown_send(const Socket &s) { (void)::shutdown(raw(s), SD_SEND); }

long send_datagram(const Socket &s, Ip ip, std::uint16_t port,
                   std::span<const std::uint8_t> bytes) {
    const auto to = address(ip, port);
    const int n = ::sendto(raw(s), reinterpret_cast<const char *>(bytes.data()),
                           static_cast<int>(bytes.size()), 0,
                           reinterpret_cast<const sockaddr *>(&to), sizeof(to));
    return n == SOCKET_ERROR ? failed : n;
}

std::optional<Datagram> receive_datagram(const Socket &s, std::span<std::uint8_t> buffer) {
    static const auto receive = receive_message(raw(s));
    if (!receive)
        return std::nullopt;
    for (;;) {
        sockaddr_in from{};
        WSABUF payload{static_cast<ULONG>(buffer.size()), reinterpret_cast<char *>(buffer.data())};
        alignas(WSACMSGHDR) std::array<char, WSA_CMSG_SPACE(sizeof(IN_PKTINFO))> control{};
        WSAMSG message{};
        message.name = reinterpret_cast<sockaddr *>(&from);
        message.namelen = sizeof(from);
        message.lpBuffers = &payload;
        message.dwBufferCount = 1;
        message.Control = {static_cast<ULONG>(control.size()), control.data()};
        DWORD n = 0;
        Datagram result;
        if (receive(raw(s), &message, &n, nullptr, nullptr) == SOCKET_ERROR) {
            const auto e = WSAGetLastError();
            // A truncated datagram is consumed; a reset refers to an earlier
            // send. Neither ends the receive loop.
            if (e == WSAEMSGSIZE) {
                result.truncated = true;
                n = static_cast<DWORD>(buffer.size());
            } else if (e == WSAECONNRESET)
                continue;
            else
                return std::nullopt;
        }
        result.size = n;
        result.from = ntohl(from.sin_addr.s_addr);
        result.from_port = ntohs(from.sin_port);
        result.truncated = result.truncated || (message.dwFlags & (MSG_TRUNC | MSG_CTRUNC)) != 0;
        for (auto *c = WSA_CMSG_FIRSTHDR(&message); c; c = WSA_CMSG_NXTHDR(&message, c)) {
            if (c->cmsg_level == IPPROTO_IP && c->cmsg_type == IP_PKTINFO &&
                c->cmsg_len >= WSA_CMSG_LEN(sizeof(IN_PKTINFO))) {
                IN_PKTINFO packet{};
                std::memcpy(&packet, WSA_CMSG_DATA(c), sizeof(packet));
                result.interface = static_cast<unsigned>(packet.ipi_ifindex);
            }
        }
        return result;
    }
}

} // namespace mcr::platform::net

#pragma once

#include "mcr/platform/lan.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

namespace mcr::platform::linux_lan {

using namespace mcr::lan;

inline std::uint64_t now_ms() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

class Socket {
  public:
    Socket() = default;
    explicit Socket(int fd) : fd_(fd) {}
    ~Socket() { reset(); }
    Socket(Socket &&s) noexcept : fd_(std::exchange(s.fd_, -1)) {}
    Socket &operator=(Socket &&s) noexcept {
        if (this != &s) {
            reset();
            fd_ = std::exchange(s.fd_, -1);
        }
        return *this;
    }
    void reset() {
        if (fd_ >= 0)
            ::close(std::exchange(fd_, -1));
    }
    [[nodiscard]] bool open() const { return fd_ >= 0; }
    [[nodiscard]] int get() const { return fd_; }
    [[nodiscard]] bool enable(int level, int flag) const {
        int one = 1;
        return setsockopt(fd_, level, flag, &one, sizeof(one)) == 0;
    }
    [[nodiscard]] std::uint16_t port() const {
        sockaddr_in addr{};
        socklen_t size = sizeof(addr);
        return getsockname(fd_, reinterpret_cast<sockaddr *>(&addr), &size) == 0
                   ? ntohs(addr.sin_port)
                   : 0;
    }

  private:
    int fd_{-1};
};

inline Socket make_socket(int type) {
    return Socket(::socket(AF_INET, type | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
}

inline sockaddr_in address(in_addr ip, std::uint16_t port) {
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_port = htons(port);
    result.sin_addr = ip;
    return result;
}

inline bool bind_to(const Socket &s, in_addr ip, std::uint16_t port) {
    const auto addr = address(ip, port);
    return ::bind(s.get(), reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) == 0;
}

inline bool retry() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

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
        : socket(std::move(s)), since(now_ms()), connecting(dialing) {}

    Reason connected(std::uint64_t now) {
        if (!admitted && now >= since && now - since >= LanEndpoint::connect_ms)
            return Reason::timeout;
        if (!connecting)
            return Reason::none;
        pollfd p{socket.get(), POLLOUT, 0};
        const auto result = ::poll(&p, 1, 0);
        if (result < 0 && errno != EINTR)
            return Reason::unavailable;
        if (result <= 0)
            return Reason::none;
        int failure = 0;
        socklen_t length = sizeof(failure);
        if (getsockopt(socket.get(), SOL_SOCKET, SO_ERROR, &failure, &length) != 0 || failure ||
            !(p.revents & POLLOUT))
            return Reason::unavailable;
        connecting = false;
        return Reason::none;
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
        const auto n = ::send(socket.get(), pending.data(),
                              std::min<std::size_t>(pending.size(), 16384), MSG_NOSIGNAL);
        if (n < 0)
            return retry() ? Reason::none : Reason::disconnected;
        pending.erase(pending.begin(), pending.begin() + n);
        stats.sent += static_cast<std::size_t>(n);
        return Reason::none;
    }

    Reason read(Session &session, PeerId id, NetworkStats &stats) {
        if (closing || connecting)
            return Reason::none;
        std::array<std::uint8_t, 8192> buf;
        if (!incoming.pending() || !deferred_) {
            const auto n = ::recv(socket.get(), buf.data(), buf.size(), 0);
            if (n == 0)
                return incoming.pending() ? Reason::malformed : Reason::disconnected;
            if (n < 0 && !retry())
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

} // namespace mcr::platform::linux_lan

#include "../../src/platform/lan_stream.hpp"
#include "check.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

// Runs against the shared endpoint on every platform with an endpoint
// (POSIX and Winsock primitives), using only loopback TCP and UDP.
namespace {
using namespace mcr::lan;
using namespace mcr::platform;
using namespace mcr::platform::net;
using mcr::platform::detail::Stream;

constexpr Ip loopback = 0x7F000001U;

// A connected, non-blocking client stream to a loopback port.
Socket dial(std::uint16_t port) {
    auto s = make_socket(Kind::stream);
    REQUIRE(s.open());
    auto state = connect_start(s, loopback, port);
    const auto until = now_ms() + 3000;
    while (state == Progress::pending) {
        REQUIRE(now_ms() < until);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        state = connect_poll(s);
    }
    REQUIRE(state == Progress::done);
    return s;
}

void send_all(const Socket &s, std::span<const std::uint8_t> bytes) {
    REQUIRE(send_stream(s, bytes) == static_cast<long>(bytes.size()));
}

void queue() {
    auto listener = make_socket(Kind::stream);
    REQUIRE(listener.open() && bind_to(listener, loopback, 0) && listen_on(listener, 1));
    auto client = dial(listener.port());
    Ip from{};
    Socket sink;
    for (auto until = now_ms() + 3000; !sink.open(); std::this_thread::yield()) {
        REQUIRE(now_ms() < until);
        sink = accept_from(listener, from);
    }
    REQUIRE(from == loopback);
    Stream stream{std::move(client)};
    NetworkStats stats{};
    REQUIRE(set_send_buffer(stream.socket, 2048));
    Message m{35, 1, 2, 1, Request{1, {Op::chat, 0, 0, 0, std::string(max_text, 'y')}}};
    // Newly accepted sockets can be one clock sample newer than the poll.
    REQUIRE(stream.connected(stream.since - 1) == Reason::none);
    REQUIRE(stream.connected(stream.since + LanEndpoint::connect_ms) == Reason::timeout);
    for (int i = 0; i < 3000; ++i) {
        const auto problem = stream.enqueue(m, stats);
        REQUIRE(stats.backlog <= LanEndpoint::max_backlog);
        if (problem != Reason::none) {
            REQUIRE(problem == Reason::overloaded && stats.sent && !stream.pending.empty());
            sink.reset();
            // The reset can take a moment to reach the sender.
            auto why = Reason::none;
            for (auto until = now_ms() + 3000; why == Reason::none && now_ms() < until;) {
                why = stream.flush(stats);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            REQUIRE(why == Reason::disconnected);
            return;
        }
        REQUIRE(stream.flush(stats) == Reason::none);
    }
    REQUIRE(false);
}

void session_test() {
    Session host;
    LanEndpoint h(host);
    const auto before = h.stats();
    REQUIRE(before.sockets == 0);
    REQUIRE(!h.browse({"missing", "127.0.0.1", true}));
    const auto all = lan_interfaces();
    const auto it = std::ranges::find(all, true, &LanInterface::loopback);
    REQUIRE(it != all.end());
    const std::vector<Seat> local{{"Host", 1}};
    const std::vector<Seat> remote{{"Other", 2}};
    REQUIRE(h.browse(*it, 0) && h.create(41, 7, local));
    const auto port = h.port();
    const auto game = h.game_port();
    REQUIRE(port && game);
    Session other;
    LanEndpoint guest(other);
    REQUIRE(guest.browse(*it, port));
    REQUIRE(!guest.create(42, 7, remote, game) && guest.problem() == Reason::unavailable);
    REQUIRE(guest.stats().sockets == 1);
    // Three connections, each missing part of Hello or speaking a different
    // framing version. None may become an admitted player.
    for (int type : {0, 1, 2}) {
        auto s = dial(game);
        auto bytes = encode({41, 0, 0, 1, Hello{{}, {{"Probe", 4}}}});
        if (type == 0)
            bytes.pop_back();
        if (type == 1)
            bytes[4] = 19;
        if (type == 2)
            bytes[9] = 1;
        send_all(s, bytes);
        h.pump();
        s.reset();
        for (int i = 0; i < 8; ++i)
            h.pump();
        REQUIRE(host.room().drivers.size() == 1 && h.stats().sockets == 2);
    }
    // Partial and coalesced traffic over a real stream.
    auto healthy = dial(game);
    const auto hello = encode({41, 0, 0, 1, Hello{{}, {{"Guest", 4}}}});
    for (auto byte : hello) {
        send_all(healthy, std::span(&byte, 1));
        h.pump();
    }
    const auto await = [&](auto ready) {
        auto until = now_ms() + 3000;
        while (!ready()) {
            REQUIRE(now_ms() < until);
            h.pump();
            guest.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    await([&] { return host.room().drivers.size() == 2; });
    const auto id = host.room().drivers[1].peer;
    auto ping = encode({41, 0, id, 2, Ping{}});
    const auto chat =
        encode({41, 0, id, 3, Request{host.room().revision, {Op::chat, 0, 0, 0, "hello"}}});
    ping.insert(ping.end(), chat.begin(), chat.end());
    send_all(healthy, ping);
    await([&] { return host.room().chat.size() == 2; });
    REQUIRE(host.room().chat.front() == "Guest has joined the game!" &&
            host.room().chat.back() == "Guest> hello");
    healthy.reset();
    await([&] { return host.room().drivers.size() == 1; });
    await([&] { return guest.directory().game(41) != nullptr; });
    h.stop();
    REQUIRE(guest.join(41, {{"Too late", 5}}));
    await([&] { return other.phase() == Phase::closed; });
    REQUIRE(other.reason() == Reason::unavailable || other.reason() == Reason::disconnected);
    REQUIRE(!guest.stats().sockets && !h.stats().sockets);
}
} // namespace

int main() {
    queue();
    session_test();
}

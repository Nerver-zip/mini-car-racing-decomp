// Independent headless client or host. No game data, display, profiles or
// shared command stream. Processes exchange the discovery port at startup.
#include "check.hpp"
#include "mcr/lan/digest.hpp"
#include "mcr/platform/lan.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include <algorithm>
#include <chrono>
#include <ranges>
#include <thread>

namespace {
using namespace mcr::lan;
using namespace mcr::platform;
using Clock = std::chrono::steady_clock;

struct Player {
    bool host;
    std::string scenario;
    std::vector<Seat> seats;
    std::size_t expected;
    std::uint16_t port;
    LanInterface interface;
    Session session;
    LanEndpoint endpoint{session};
    Generation generation{};
    Phase previous{Phase::closed};
    std::uint32_t matches{};
    bool ready{};
    bool pausing{};
    bool dropped{};
    std::uint64_t commands{};
    std::uint64_t checks{};

    void start() {
        REQUIRE(!endpoint.stats().sockets);
        REQUIRE(endpoint.browse(interface, port));
        if (host) {
            generation = new_lan_generation();
            REQUIRE(endpoint.create(generation, 73, seats));
            port = endpoint.port();
            REQUIRE(endpoint.game_port() && port);
            REQUIRE(session.choose(Mode::versus));
            std::cout << "LISTEN " << port << ' ' << endpoint.game_port() << ' ' << generation
                      << std::endl;
        }
        previous = Phase::closed;
        ready = pausing = dropped = false;
        matches = 0;
    }

    void menu(bool entry) {
        const auto &room = session.room();
        switch (session.phase()) {
        case Phase::browsing:
            if (!endpoint.directory().games().empty()) {
                const auto &game = endpoint.directory().games().front();
                if (interface.loopback)
                    REQUIRE(game.address == "127.0.0.1");
                REQUIRE(game.generation != generation && game.info.name == "Alpha0");
                generation = game.generation;
                REQUIRE(endpoint.join(generation, seats));
            }
            break;
        case Phase::lobby:
            if (host) {
                if (room.drivers.size() == expected && room.ready() &&
                    std::ranges::count_if(room.chat, [](const auto &line) {
                        return line.ends_with("> Ready to play");
                    }) == static_cast<std::ptrdiff_t>(room.peers.size() - 1)) {
                    REQUIRE(session.options());
                    REQUIRE(room.chat.empty());
                }
            } else {
                if (entry) {
                    REQUIRE(session.act({Op::chat, 0, 0, 0, "Ready to play"}));
                    REQUIRE(session.act({Op::emblem, room.find(session.id(), 0)->id}));
                }
                if (room.drivers.size() == expected && !room.peer(session.id())->ready &&
                    revision != room.revision) {
                    REQUIRE(session.act({Op::ready}));
                    revision = room.revision;
                }
            }
            break;
        case Phase::options:
            if (host) {
                REQUIRE(session.configure({Mode::versus, 0, 1, 0, 55}));
                REQUIRE(session.act({Op::chat, 0, 0, 0, "Welcome"}));
                REQUIRE(session.shop());
            }
            break;
        case Phase::garage:
            if (entry) {
                if (!matches)
                    REQUIRE(!room.chat.empty() && room.chat.back() == "Alpha0> Welcome");
                else
                    REQUIRE(room.chat.empty());
                for (const auto &d : room.drivers)
                    if (d.peer == session.id() && !d.car)
                        REQUIRE(
                            session.act({Op::buy_car, d.id, static_cast<std::uint8_t>(d.id % 2)}));
                REQUIRE(session.act({Op::start}));
            }
            break;
        case Phase::course:
            if (host) {
                REQUIRE(session.course(static_cast<std::uint8_t>(matches)));
                REQUIRE(session.launch());
            }
            break;
        case Phase::loading:
            if (entry) {
                REQUIRE(room.drivers.size() == expected && room.course == matches);
                for (const auto &d : room.drivers)
                    REQUIRE(d.car && d.car->model == d.id % 2);
                REQUIRE(session.loaded(93));
            }
            break;
        case Phase::paused:
            if (host) {
                if (scenario == "kill" || scenario == "hang" || scenario == "leave") {
                    REQUIRE(!room.connected(2) && room.drivers.back().surrendered);
                    if (!dropped) {
                        auto it = room.chat.rbegin();
                        for (const auto &d : room.drivers | std::views::reverse) {
                            if (d.peer != 2)
                                continue;
                            REQUIRE(it != room.chat.rend() &&
                                    *it == d.identity.name + " has left the game!");
                            ++it;
                        }
                        REQUIRE(it != room.chat.rend() && *it == "Alpha0> Welcome");
                    }
                    dropped = true;
                }
                if (room.ready())
                    REQUIRE(session.resume());
            } else if (entry)
                REQUIRE(session.act({Op::ready}));
            break;
        case Phase::results:
            if (entry) {
                ++matches;
                REQUIRE(session.stats().verified == 120);
                for (auto &d : room.drivers)
                    REQUIRE(d.points == static_cast<int>(100 * matches));
                REQUIRE(session.act({Op::advance}));
            }
            break;
        case Phase::rating:
            if (matches < 2) {
                if (entry)
                    REQUIRE(session.act({Op::advance}));
            } else if (host && std::ranges::all_of(room.peers, [](const Peer &p) {
                           return !p.connected || p.phase == Phase::rating;
                       }))
                session.leave();
            break;
        default:
            break;
        }
    }

    std::uint32_t revision{};

    // Even IDs drive like a keyboard (endpoints only). Odd IDs drive like an
    // analog controller: intermediate values, both endpoints and neutral
    // occur, with a weapon press on every third command.
    static Command drive(DriverId id, std::uint32_t tick) {
        const auto step = tick / 4;
        if (id % 2)
            return {static_cast<std::uint8_t>(step % 3 ? 0 : 1), false,
                    static_cast<std::int16_t>((id * 97 + step * 131) % 2049 - 1024),
                    static_cast<std::int16_t>((id * 53 + step * 71) % 2049 - 1024)};
        return command_from_mask(static_cast<std::uint16_t>(1U | ((id + step) % 2 ? 4U : 8U)));
    }

    void race() {
        const auto &room = session.room();
        const auto &stats = session.stats();
        if (!host && stats.consumed >= 8 &&
            (scenario == "kill" || scenario == "hang" || scenario == "leave")) {
            if (scenario == "leave") {
                session.leave();
                return;
            }
            std::cout << "STOPPED" << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(25));
            REQUIRE(false);
        }
        if (scenario == "pair" && !host && !pausing && stats.consumed >= 36) {
            pausing = true;
            REQUIRE(session.act({Op::pause}));
        }
        while (session.needs_input()) {
            Commands local{};
            for (std::size_t i = 0; i < room.drivers.size(); ++i) {
                const auto &d = room.drivers[i];
                if (d.peer == session.id())
                    local[i] = drive(d.id, stats.offered);
            }
            REQUIRE(session.submit(local));
            ++commands;
        }
        if (const auto *b = session.window()) {
            Hash hash;
            hash.add(session.round());
            hash.add(b->input.tick);
            hash.add(b->surrendered);
            for (std::size_t i = 0; i < room.drivers.size(); ++i) {
                auto wanted = (b->surrendered & (1U << i)) ? Command{}
                                                           : drive(room.drivers[i].id, b->input.tick);
                REQUIRE(b->input.commands[i] == wanted);
            }
            hash.add(b->input.commands);
            auto value = hash.value();
            std::array<Digest, 4> digests{value, value + 1, value + 2, value + 3};
            if (scenario == "corrupt" && !host && stats.consumed == 16)
                ++digests[2];
            ++checks;
            if (!session.commit(digests)) {
                REQUIRE(session.reason() == Reason::desync);
                return;
            }
            if (stats.consumed == 120) {
                Settlement result{value, {}};
                for (const auto &d : room.drivers)
                    result.humans.push_back({d.id, d.credits + 500, d.points + 100});
                REQUIRE(session.finish(result));
            }
        }
    }

    void play() {
        const auto begin = Clock::now();
        start();
        while (session.phase() != Phase::closed) {
            REQUIRE(Clock::now() - begin < std::chrono::seconds(24));
            endpoint.pump();
            const auto phase = session.phase();
            const bool changed = phase != previous;
            previous = phase;
            if (changed)
                std::cout << (host ? "host " : "guest ") << session.round() << ' '
                          << describe(phase) << " tick " << session.stats().consumed << std::endl;
            if (phase == Phase::racing)
                race();
            else
                menu(changed);
            endpoint.pump();
            if (!host && scenario == "slow" && phase == Phase::racing)
                std::this_thread::sleep_for(std::chrono::milliseconds(8 + checks % 9));
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        endpoint.stop();
        std::cout << "session ended " << describe(session.reason()) << std::endl;
        if (scenario == "corrupt") {
            REQUIRE(session.reason() == Reason::desync);
            if (host)
                REQUIRE(session.stats().mismatch == 18);
        } else if (!host && scenario == "leave")
            REQUIRE(session.reason() == Reason::left);
        else {
            REQUIRE(session.reason() == Reason::host_quit && matches == 2);
            if (scenario == "kill" || scenario == "hang" || scenario == "leave")
                REQUIRE(dropped);
        }
        auto s = endpoint.stats();
        REQUIRE(!s.sockets && s.backlog < LanEndpoint::max_backlog && s.received && s.sent);
        std::cout
            << "PASS " << generation << ' ' << commands << ' ' << checks << ' ' << s.sent << ' '
            << s.received << ' ' << s.backlog << ' ' << s.rejected << ' '
            << std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - begin).count()
            << std::endl;
        revision = 0;
    }
};
} // namespace

int main(int argc, char **argv) {
    const auto routes = lan_interfaces();
    if (argc == 2 && std::string(argv[1]) == "interfaces") {
        for (const auto &r : routes)
            std::cout << r.name << '\t' << r.address << (r.loopback ? "\tloopback" : "") << '\n';
        return 0;
    }
    REQUIRE(argc == 7);
    // "loopback" selects the loopback route on any platform; interface
    // names differ between Linux, Windows and Wine.
    const std::string wanted = argv[3];
    const auto it = wanted == "loopback"
                        ? std::ranges::find(routes, true, &LanInterface::loopback)
                        : std::ranges::find(routes, wanted, &LanInterface::name);
    REQUIRE(it != routes.end());
    const bool host = std::string(argv[1]) == "host";
    std::vector<Seat> seats;
    for (int i = 0; i < std::stoi(argv[4]); ++i)
        seats.push_back({(host ? "Alpha" : "Echo") + std::to_string(i), 1});
    Player player{
        host, argv[2],  seats, std::stoul(argv[5]), static_cast<std::uint16_t>(std::stoi(argv[6])),
        *it,  Session{{rules_version, lockstep, 0, mcr::simulation::dmath::arithmetic_fingerprint()}}};
    player.play();
    if (player.scenario == "pair")
        player.play();
}

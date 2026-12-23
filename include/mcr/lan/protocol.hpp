#pragma once

#include "mcr/app/frontend_garage.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace mcr::lan {

using PeerId = std::uint32_t;
using DriverId = std::uint32_t;
using Generation = std::uint64_t;
using Digest = std::uint64_t;
using Bytes = std::vector<std::uint8_t>;

inline constexpr PeerId host_id = 1;
inline constexpr std::size_t max_drivers = 8;
inline constexpr std::size_t max_seats = 4;
inline constexpr std::size_t max_lines = 5;
inline constexpr std::size_t max_name = 16;
inline constexpr std::size_t max_text = 49;
inline constexpr std::size_t max_frame = 2048;
// Discovery stays at version 1 so builds of every protocol version list
// each other (Listing::version reports the protocol). Protocol 2 (MCR-18)
// carries the arithmetic fingerprint in Hello. Protocol 3 (MCRE-01, game
// 0.4.0) replaces the nine-bit key mask with quantized analog commands and
// adds the exact game version to Hello.
inline constexpr std::uint16_t discovery_version = 1;
// Protocol 4 lets the host publish a window without waiting for a late
// command: Bundle marks the rows it had to fill in.
inline constexpr std::uint16_t protocol_version = 4;
inline constexpr std::size_t max_game_version = 32;
// Rules 6 (MCR-18): deterministic simulation math replaces the C library.
// Rules 7: network races use portable trigonometry for every precision, so
// Intel, AMD and ARM64 processors compute the same race.
// Rules 8: a car lost off the road before its first line recovers on the last
// road face, to the last bit of the original (FUN_0040ab00).
inline constexpr std::uint32_t rules_version = 8;
inline constexpr std::uint32_t lockstep = 1;
inline constexpr std::uint32_t ticks_per_input = 4;
// Digital key masks remain the format of recorded and scripted inputs
// (original replays, MCR_LAN_INPUTS). Bits 0..8 are forward, reverse, left,
// right, three front channels, extra and rear. They are converted with
// command_from_mask before submission and never travel on the wire.
inline constexpr std::uint16_t button_mask = 0x1ff;
// A standalone script value, mutually exclusive with the key mask. Used by
// original replays where the group contained no update for this seat.
// A missing native packet always blocks the simulation.
inline constexpr std::uint16_t retain_controls = 0x200;
[[nodiscard]] constexpr bool valid_mask(std::uint32_t value) noexcept {
    return value <= button_mask || value == retain_controls;
}

// Protocol 3 analog axes are integers in [-analog_scale, analog_scale].
// Dividing by a power of two is exact in binary32, so every peer applies
// the same value without rounding. Digital keys use the endpoints.
inline constexpr std::int16_t analog_scale = 1024;
inline constexpr std::uint8_t action_bits = 0x1f;
inline constexpr std::uint8_t retain_flag = 0x80;

// One driver's command for one four-tick window. `actions` keeps the
// RaceRequest order: front 1..3, extra, rear. Steering is negative left;
// throttle is positive forward and negative brake/reverse, after opposing
// pedals have been balanced by the sender. `retain` is standalone.
struct Command {
    std::uint8_t actions{};
    bool retain{};
    std::int16_t steering{};
    std::int16_t throttle{};
    bool operator==(const Command &) const = default;
    [[nodiscard]] constexpr bool empty() const noexcept {
        return !actions && !retain && !steering && !throttle;
    }
};

[[nodiscard]] constexpr bool valid(const Command &c) noexcept {
    const auto axis = [](std::int16_t v) { return v >= -analog_scale && v <= analog_scale; };
    if (c.retain)
        return !c.actions && !c.steering && !c.throttle;
    return c.actions <= action_bits && axis(c.steering) && axis(c.throttle);
}

// Exact for every valid script value: digital keys contribute full scale
// and opposite keys cancel, as in original_input_from_drive_keys.
[[nodiscard]] constexpr Command command_from_mask(std::uint16_t mask) noexcept {
    if (mask == retain_controls)
        return {0, true, 0, 0};
    const auto key = [&](unsigned bit) { return ((mask >> bit) & 1U) ? analog_scale : 0; };
    return {static_cast<std::uint8_t>((mask >> 4) & action_bits), false,
            static_cast<std::int16_t>(key(3) - key(2)), static_cast<std::int16_t>(key(0) - key(1))};
}

// The wire byte that carries actions and the retain flag.
[[nodiscard]] constexpr std::uint8_t command_flags(const Command &c) noexcept {
    return static_cast<std::uint8_t>(c.actions | (c.retain ? retain_flag : 0));
}

enum class Mode : std::uint8_t { championship, versus, deathmatch, capture, keep };
[[nodiscard]] constexpr bool fun(Mode mode) noexcept { return mode >= Mode::deathmatch; }

enum class Phase : std::uint8_t {
    browsing,
    connecting,
    lobby,
    options,
    garage,
    waiting,
    course,
    loading,
    racing,
    paused,
    settling,
    results,
    rating,
    ending,
    closed
};

enum class Reason : std::uint8_t {
    none,
    left,
    kicked,
    host_quit,
    disconnected,
    timeout,
    full,
    started,
    incompatible,
    rules,
    content,
    capabilities,
    malformed,
    overloaded,
    setup_mismatch,
    desync,
    settlement_mismatch,
    load_failed,
    unavailable,
    // A host without a qualifying seat ends the league for everyone when
    // it leaves its Game Over (0x432180); peers return to Main.
    eliminated,
    // Protocol 3: the host requires the exact same game version.
    version
};

[[nodiscard]] std::string_view describe(Reason reason) noexcept;
[[nodiscard]] std::string_view describe(Phase phase) noexcept;

// Contents identify game data consumed by the simulation. OS, input devices,
// installation paths and executable identity are deliberately absent.
// `arithmetic` is the simulation's own measurement of its floating-point
// results (simulation::arithmetic_fingerprint): peers whose builds or
// processors would round differently are refused when they join (Hello).
// Discovery listings omit it; the version-one Listing layout is frozen.
// `game` is the release version (for example "0.4.0"), compared exactly in
// Hello. Listings omit it too.
struct Compatibility {
    std::uint32_t rules{rules_version};
    std::uint32_t features{lockstep};
    Digest content{};
    Digest arithmetic{};
    std::string game{"unversioned"}; // the game sets its release version
};

struct Seat {
    std::string name;
    std::uint8_t emblem{};
};

struct Settings {
    Mode mode{Mode::championship};
    std::uint8_t difficulty{1};
    std::uint8_t laps{4};
    std::uint8_t computers{};
    std::uint8_t money{};
    std::uint8_t limit{10};
    bool minutes{};
    bool operator==(const Settings &) const = default;
};

struct Driver {
    DriverId id{};
    PeerId peer{};
    std::uint8_t seat{};
    Seat identity;
    bool active{true};
    bool surrendered{};
    std::int32_t credits{};
    std::int32_t points{};
    std::optional<app::VehicleLoadout> car;
};

struct Peer {
    PeerId id{};
    Phase phase{Phase::lobby};
    bool ready{};
    bool connected{true};
};

struct Room {
    std::uint32_t revision{1};
    std::uint32_t seed{};
    Settings settings;
    std::uint8_t course{};
    std::vector<Peer> peers;
    std::vector<Driver> drivers; // Human rows freeze when shopping begins.
    std::vector<std::string> chat;

    [[nodiscard]] const Peer *peer(PeerId id) const noexcept;
    [[nodiscard]] const Driver *find(PeerId owner, std::uint8_t seat) const noexcept;
    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] bool connected(PeerId owner) const noexcept;
    [[nodiscard]] bool playing(PeerId owner) const noexcept;
};

struct Hello {
    Compatibility compatibility;
    std::vector<Seat> seats;
};
struct State {
    PeerId recipient{};
    Room room;
};

enum class Op : std::uint8_t {
    ready,
    emblem,
    chat,
    buy_car,
    buy_item,
    upgrade,
    sell,
    swap,
    start,
    pause,
    surrender,
    advance
};

struct Action {
    Op op{};
    DriverId driver{};
    std::uint8_t value{};
    std::uint8_t category{};
    std::string text{};
};

struct Request {
    std::uint32_t revision{};
    Action action;
};

struct Loaded {
    Digest setup{};
};

// Each participant supplies a complete command or an explicit retain command.
using Commands = std::array<Command, max_drivers>;
struct Input {
    std::uint32_t tick{};
    Commands commands{};
};
struct Bundle {
    Input input;
    std::uint8_t surrendered{}; // absolute mask for this window
    // Rows whose command for exactly this tick had not reached the host.
    std::uint8_t substituted{};
};
struct Check {
    std::uint32_t tick{};
    std::array<Digest, ticks_per_input> hashes{};
};
struct Vote {
    std::uint32_t tick{};
    Digest ledger{};
};
struct Bye {
    Reason reason{};
};
struct Ping {};

// Keep UDP discovery independently versioned so an older browser can
// explain a newer game's protocol before the user attempts to join.
struct Query {
    std::uint32_t nonce{};
};
struct Listing {
    std::uint32_t nonce{};
    Compatibility compatibility;
    std::string name;
    Mode mode{};
    std::uint8_t humans{};
    std::uint16_t port{};
    std::uint16_t version{protocol_version};
};

using Payload = std::variant<Hello, State, Request, Loaded, Input, Bundle, Check, Vote, Bye, Ping,
                             Query, Listing>;
struct Message {
    Generation session{};
    std::uint32_t round{};
    PeerId sender{};
    std::uint32_t sequence{};
    Payload payload;
};

[[nodiscard]] Reason compatible(const Compatibility &expected, const Compatibility &other) noexcept;
[[nodiscard]] bool valid_text(std::string_view text, std::size_t limit) noexcept;
[[nodiscard]] bool valid(const Seat &seat) noexcept;
[[nodiscard]] bool valid(const Settings &settings, std::size_t humans) noexcept;
[[nodiscard]] bool valid(const Room &room) noexcept;
[[nodiscard]] bool valid(const Action &action) noexcept;
// Printable SemVer-like text without spaces, at most max_game_version bytes.
[[nodiscard]] bool valid_game_version(std::string_view version) noexcept;

// A single strict little-endian frame. Empty output indicates invalid data.
[[nodiscard]] Bytes encode(const Message &message);
// Same canonical room fields as a State message, with transient lines omitted.
[[nodiscard]] Bytes encode_setup(Room snapshot);
[[nodiscard]] std::optional<Message> decode(std::span<const std::uint8_t> bytes);

// Caller consumes all complete frames after each bounded read. A failed
// framer is terminal for its connection.
class Framer {
  public:
    [[nodiscard]] bool append(std::span<const std::uint8_t> bytes);
    [[nodiscard]] std::optional<Message> take();
    [[nodiscard]] bool failed() const noexcept { return error_ != Reason::none; }
    [[nodiscard]] Reason error() const noexcept { return error_; }
    [[nodiscard]] bool pending() const noexcept { return !data_.empty(); }

  private:
    Bytes data_;
    Reason error_{};
};

} // namespace mcr::lan

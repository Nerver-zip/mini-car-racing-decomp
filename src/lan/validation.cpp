#include "mcr/lan/protocol.hpp"

#include "mcr/simulation/championship.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"

#include <algorithm>
#include <array>

namespace mcr::lan {

std::string_view describe(Reason reason) noexcept {
    switch (reason) {
    case Reason::none:
        return "";
    case Reason::left:
        return "Left the game.";
    case Reason::kicked:
        return "You have been kicked by the host!";
    case Reason::host_quit:
        return "Host has quit the game!";
    case Reason::disconnected:
        return "Connection lost.";
    case Reason::timeout:
        return "The other computer stopped responding.";
    case Reason::full:
        return "Not enough places for your drivers.";
    case Reason::started:
        return "This game has already started.";
    case Reason::incompatible:
        return "Incompatible network version.";
    case Reason::rules:
        return "Different simulation versions.";
    case Reason::content:
        return "The game data does not match.";
    case Reason::capabilities:
        return "Incompatible multiplayer features.";
    case Reason::malformed:
        return "Invalid network message.";
    case Reason::overloaded:
        return "Network queue full.";
    case Reason::setup_mismatch:
        return "The starting grids do not match.";
    case Reason::desync:
        return "Race out of sync. No awards applied.";
    case Reason::settlement_mismatch:
        return "Results disagree. No awards applied.";
    case Reason::load_failed:
        return "A player could not load the race.";
    case Reason::unavailable:
        return "Cannot open the network connection.";
    case Reason::eliminated:
        return "The host could not qualify.";
    case Reason::version:
        return "The other computer runs a different game version.";
    }
    return "Unknown network error.";
}

std::string_view describe(Phase phase) noexcept {
    static constexpr std::array names{"browsing", "connecting", "lobby",   "options", "garage",
                                      "waiting",  "course",     "loading", "racing",  "paused",
                                      "settling", "results",    "rating",  "ending",  "closed"};
    const auto i = static_cast<std::size_t>(phase);
    return i < names.size() ? names[i] : "unknown";
}

bool valid_game_version(std::string_view version) noexcept {
    if (version.empty() || version.size() > max_game_version)
        return false;
    return std::ranges::all_of(version, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               c == '.' || c == '-' || c == '+';
    });
}

Reason compatible(const Compatibility &expected, const Compatibility &other) noexcept {
    if (expected.game != other.game)
        return Reason::version;
    if (expected.rules != other.rules || expected.arithmetic != other.arithmetic)
        return Reason::rules;
    if (expected.content != other.content)
        return Reason::content;
    if ((other.features & expected.features) != expected.features)
        return Reason::capabilities;
    return Reason::none;
}

const Peer *Room::peer(PeerId id) const noexcept {
    const auto it = std::ranges::find(peers, id, &Peer::id);
    return it == peers.end() ? nullptr : &*it;
}

const Driver *Room::find(PeerId owner, std::uint8_t seat) const noexcept {
    const auto it = std::ranges::find_if(
        drivers, [=](const Driver &d) { return d.peer == owner && d.seat == seat; });
    return it == drivers.end() ? nullptr : &*it;
}

bool Room::ready() const noexcept {
    return std::ranges::all_of(
        peers, [](const Peer &p) { return p.id == host_id || !p.connected || p.ready; });
}

bool Room::connected(PeerId owner) const noexcept {
    const auto *p = peer(owner);
    return p != nullptr && p->connected;
}

bool Room::playing(PeerId owner) const noexcept {
    return connected(owner) && std::ranges::any_of(drivers, [=](const Driver &d) {
               return d.peer == owner && d.active;
           });
}

bool valid_text(std::string_view text, std::size_t limit) noexcept {
    if (text.size() > limit)
        return false;
    // Scalar UTF-8, no controls, overlong forms, surrogates or bidi overrides.
    for (std::size_t pos = 0; pos < text.size();) {
        const auto lead = static_cast<std::uint8_t>(text[pos++]);
        if (lead < 0x20 || lead == 0x7f)
            return false;
        if (lead < 0x80)
            continue;
        if (lead < 0xc2 || lead > 0xf4)
            return false;
        const unsigned n = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        std::uint32_t cp = lead & (0x3fU >> n);
        for (unsigned i = 0; i < n; ++i) {
            if (pos >= text.size())
                return false;
            const auto tail = static_cast<std::uint8_t>(text[pos++]);
            if ((tail & 0xc0U) != 0x80)
                return false;
            cp = cp * 64 + (tail & 0x3fU);
        }
        if (cp < 0xa0 || (n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) ||
            (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff || (cp >= 0x2028 && cp <= 0x202e) ||
            (cp >= 0x2066 && cp <= 0x2069))
            return false;
    }
    return true;
}

bool valid(const Seat &seat) noexcept {
    return seat.emblem < app::frontend_emblem_count &&
           seat.name.find_first_not_of(' ') != std::string::npos && valid_text(seat.name, max_name);
}

bool valid(const Settings &s, std::size_t humans) noexcept {
    return humans > 0 && humans <= max_drivers && s.mode <= Mode::keep && s.difficulty < 3 &&
           s.laps > 0 && s.laps <= 8 && s.money <= 100 && s.limit > 0 && s.limit <= 100 &&
           (s.mode == Mode::versus ? s.computers <= max_drivers - humans : s.computers == 0);
}

namespace {
bool valid_car(const app::VehicleLoadout &car) noexcept {
    using namespace app;
    if (car.model >= frontend_vehicle_prices.size() || car.motor > garage_maximum_level ||
        car.armor > garage_maximum_level || car.tires > garage_maximum_level)
        return false;
    auto item = [&](GarageItem part, GarageCategory category) {
        return part.level == 0 ||
               (part.level <= garage_maximum_level && part.cell < garage_item_count(category) &&
                garage_item_available(car.model, category, part.cell));
    };
    for (std::size_t i = 0; i < car.front.size(); ++i) {
        if (!item(car.front[i], GarageCategory::weapons) ||
            (car.front[i].level && i >= frontend_vehicle_front_mounts[car.model]))
            return false;
    }
    return item(car.back, GarageCategory::defense) && item(car.special, GarageCategory::special) &&
           item(car.extra, GarageCategory::special) && car.special.level <= 1 &&
           (!car.special.level || car.special.cell < 2) &&
           (!car.extra.level || car.extra.cell >= 2);
}
} // namespace

bool valid(const Room &room) noexcept {
    const auto courses = room.settings.mode == Mode::championship
                             ? simulation::championship_leagues * simulation::championship_courses_per_league
                             : fun(room.settings.mode) ? app::frontend_fun_track_count : 35;
    if (room.revision == 0 || !valid(room.settings, room.drivers.size()) ||
        room.course >= courses ||
        room.peers.empty() || room.peers.size() > room.drivers.size() ||
        room.peers[0].id != host_id || !room.peers[0].connected || room.chat.size() > max_lines)
        return false;

    for (const auto &line : room.chat)
        if (!valid_text(line, max_name + 2 + max_text))
            return false;
    for (const auto &peer : room.peers) {
        if (!peer.id || peer.phase < Phase::lobby || peer.phase >= Phase::closed ||
            room.peer(peer.id) != &peer || room.find(peer.id, 0) == nullptr)
            return false;
    }
    std::array<bool, app::frontend_emblem_count> used{};
    DriverId previous{};
    for (const auto &d : room.drivers) {
        if (d.id <= previous || !room.peer(d.peer) || d.seat >= max_seats ||
            room.find(d.peer, d.seat) != &d || (d.seat && !room.find(d.peer, d.seat - 1)) ||
            !valid(d.identity) || used[d.identity.emblem] || d.credits < 0 ||
            d.credits > 100000000 || (d.car && !valid_car(*d.car)))
            return false;
        used[d.identity.emblem] = true;
        previous = d.id;
    }
    return true;
}

bool valid(const Action &a) noexcept {
    if (a.op > Op::advance || (a.op != Op::chat && !a.text.empty()) ||
        (a.op != Op::buy_item && a.category != 0))
        return false;
    switch (a.op) {
    case Op::chat:
        return valid_text(a.text, max_text) && !a.value;
    case Op::emblem:
        return a.driver && !a.value;
    case Op::buy_car:
        return a.driver && a.value < app::frontend_vehicle_prices.size();
    case Op::buy_item:
        return a.driver && a.category <= 2 &&
               a.value < app::garage_item_count(static_cast<app::GarageCategory>(a.category));
    case Op::upgrade:
    case Op::sell:
        return a.driver && a.value <= static_cast<std::uint8_t>(app::GarageSlot::tires);
    case Op::swap:
        return a.driver && a.value < 2;
    case Op::surrender:
        return !a.value;
    default:
        return !a.driver && !a.value;
    }
}

} // namespace mcr::lan

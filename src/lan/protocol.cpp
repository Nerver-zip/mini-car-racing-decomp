#include "mcr/lan/protocol.hpp"

#include <algorithm>
#include <bit>
#include <concepts>
#include <limits>
#include <type_traits>

namespace mcr::lan {
namespace {

// Header offsets are part of the published byte fixtures in formats/.
constexpr std::array<std::uint8_t, 4> magic{'M', 'C', 'R', 'L'};
constexpr std::size_t header = 30;

constexpr std::uint16_t envelope_version(std::uint8_t kind) noexcept {
    return kind == 11 || kind == 12 ? discovery_version : protocol_version;
}

std::uint16_t word(std::span<const std::uint8_t> data, std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(data[offset] | (data[offset + 1] << 8));
}

Reason prefix(std::span<const std::uint8_t> data) noexcept {
    if (!std::ranges::equal(magic, data.first(4)))
        return Reason::malformed;
    if (word(data, 4) != envelope_version(data[8]))
        return Reason::incompatible;
    const auto size = word(data, 6);
    if (size < header || size > max_frame)
        return Reason::malformed;
    return Reason::none;
}

struct Writer {
    static constexpr bool reading = false;
    Bytes bytes;
    bool ok{true};

    template <std::unsigned_integral T> void number(T value) {
        for (std::size_t i = 0; i < sizeof(T); ++i)
            bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
    void text(const std::string &s) {
        if (s.size() > 255) {
            ok = false;
            return;
        }
        number(static_cast<std::uint8_t>(s.size()));
        bytes.insert(bytes.end(), s.begin(), s.end());
    }
};

struct Reader {
    static constexpr bool reading = true;
    std::span<const std::uint8_t> bytes;
    bool ok{true};

    template <std::unsigned_integral T> void number(T &value) noexcept {
        if (!ok || bytes.size() < sizeof(T)) {
            ok = false;
            return;
        }
        std::uint64_t bits{};
        for (std::size_t i = 0; i < sizeof(T); ++i)
            bits |= std::uint64_t{bytes[i]} << (8 * i);
        value = static_cast<T>(bits);
        bytes = bytes.subspan(sizeof(T));
    }
    void text(std::string &s) {
        std::uint8_t n{};
        number(n);
        if (!ok || n > bytes.size()) {
            ok = false;
            return;
        }
        s.assign(bytes.begin(), bytes.begin() + n);
        bytes = bytes.subspan(n);
    }
};

template <class IO, class T> void field(IO &io, T &item) {
    if constexpr (std::is_enum_v<T>) {
        auto byte = static_cast<std::uint8_t>(item);
        io.number(byte);
        if constexpr (IO::reading)
            item = static_cast<T>(byte);
    } else if constexpr (std::is_same_v<T, bool>) {
        auto byte = static_cast<std::uint8_t>(item);
        io.number(byte);
        if (byte > 1)
            io.ok = false;
        if constexpr (IO::reading)
            item = byte != 0;
    } else if constexpr (std::is_same_v<T, std::int32_t>) {
        auto bits = std::bit_cast<std::uint32_t>(item);
        io.number(bits);
        if constexpr (IO::reading)
            item = std::bit_cast<std::int32_t>(bits);
    } else if constexpr (std::is_same_v<T, std::string>)
        io.text(item);
    else
        io.number(item);
}

template <class IO, class... T> void fields(IO &io, T &...items) { (field(io, items), ...); }

template <class IO, class T, class Transfer>
void list(IO &io, std::vector<T> &items, std::size_t bound, Transfer transfer) {
    if (items.size() > bound) {
        io.ok = false;
        return;
    }
    auto count = static_cast<std::uint8_t>(items.size());
    io.number(count);
    if (count > bound || !io.ok) {
        io.ok = false;
        return;
    }
    if constexpr (IO::reading)
        items.resize(count);
    for (auto &item : items)
        transfer(item);
}

template <class IO> void driver(IO &io, Driver &d) {
    bool has_car = d.car.has_value();
    fields(io, d.id, d.peer, d.seat, d.identity.name, d.identity.emblem, d.active, d.surrendered,
           d.credits, d.points, has_car);
    if (!has_car)
        return;
    if constexpr (IO::reading)
        d.car.emplace();
    auto &c = *d.car;
    fields(io, c.model, c.motor, c.armor, c.tires);
    for (auto &part : c.front)
        fields(io, part.cell, part.level);
    fields(io, c.back.cell, c.back.level, c.special.cell, c.special.level, c.extra.cell,
           c.extra.level);
}

template <class IO> void room(IO &io, Room &r) {
    auto &s = r.settings;
    fields(io, r.revision, r.seed, s.mode, s.difficulty, s.laps, s.computers, s.money, s.limit,
           s.minutes, r.course);
    list(io, r.peers, max_drivers,
         [&](Peer &p) { fields(io, p.id, p.phase, p.ready, p.connected); });
    list(io, r.drivers, max_drivers, [&](Driver &d) { driver(io, d); });
    list(io, r.chat, max_lines, [&](std::string &s) { io.text(s); });
    if (!valid(r))
        io.ok = false;
}

template <class IO> void compatibility(IO &io, Compatibility &c) {
    fields(io, c.rules, c.features, c.content);
}

template <class IO> void axis(IO &io, std::int16_t &value) {
    auto bits = std::bit_cast<std::uint16_t>(value);
    io.number(bits);
    if constexpr (IO::reading)
        value = std::bit_cast<std::int16_t>(bits);
}

// Protocol 3: u8 flags (actions in bits 0..4, retain in bit 7), then i16
// steering and i16 throttle, per participant row.
template <class IO> void input(IO &io, Input &i) {
    io.number(i.tick);
    if (i.tick % ticks_per_input)
        io.ok = false;
    for (auto &c : i.commands) {
        auto flags = command_flags(c);
        io.number(flags);
        if (flags & ~(action_bits | retain_flag))
            io.ok = false;
        if constexpr (IO::reading) {
            c.actions = flags & action_bits;
            c.retain = (flags & retain_flag) != 0;
        }
        axis(io, c.steering);
        axis(io, c.throttle);
        if (!valid(c))
            io.ok = false;
    }
}

// The variant ordering is versioned and pinned by tests. This is the single
// field list used for both directions, including locally generated traffic.
template <class IO, class T> void body(IO &io, T &p) {
    if constexpr (std::is_same_v<T, Hello>) {
        compatibility(io, p.compatibility);
        io.number(p.compatibility.arithmetic);
        io.text(p.compatibility.game);
        if (!valid_game_version(p.compatibility.game))
            io.ok = false;
        list(io, p.seats, max_seats, [&](Seat &seat) {
            fields(io, seat.name, seat.emblem);
            if (!valid(seat))
                io.ok = false;
        });
        if (p.seats.empty())
            io.ok = false;
    } else if constexpr (std::is_same_v<T, State>) {
        io.number(p.recipient);
        room(io, p.room);
        if (p.recipient <= host_id || !p.room.connected(p.recipient))
            io.ok = false;
    } else if constexpr (std::is_same_v<T, Request>) {
        auto &a = p.action;
        fields(io, p.revision, a.op, a.driver, a.value, a.category, a.text);
        if (!valid(a))
            io.ok = false;
    } else if constexpr (std::is_same_v<T, Loaded>)
        io.number(p.setup);
    else if constexpr (std::is_same_v<T, Input>)
        input(io, p);
    else if constexpr (std::is_same_v<T, Bundle>) {
        input(io, p.input);
        io.number(p.surrendered);
        io.number(p.substituted);
    } else if constexpr (std::is_same_v<T, Check>) {
        io.number(p.tick);
        for (auto &h : p.hashes)
            io.number(h);
    } else if constexpr (std::is_same_v<T, Vote>)
        fields(io, p.tick, p.ledger);
    else if constexpr (std::is_same_v<T, Bye>) {
        field(io, p.reason);
        if (p.reason == Reason::none || p.reason > Reason::version)
            io.ok = false;
    } else if constexpr (std::is_same_v<T, Query>)
        io.number(p.nonce);
    else if constexpr (std::is_same_v<T, Listing>) {
        io.number(p.nonce);
        compatibility(io, p.compatibility);
        fields(io, p.name, p.mode, p.humans, p.port, p.version);
        if (!valid(Seat{p.name, 0}) || p.mode > Mode::keep || !p.humans || p.humans > max_drivers ||
            !p.port)
            io.ok = false;
    } else
        static_assert(std::is_same_v<T, Ping>);
}

template <std::size_t Index = 0>
void select_payload(Reader &r, Payload &payload, std::uint8_t tag) {
    if constexpr (Index < std::variant_size_v<Payload>) {
        if (tag == Index + 1)
            body(r, payload.emplace<Index>());
        else
            select_payload<Index + 1>(r, payload, tag);
    } else
        r.ok = false;
}

} // namespace

Bytes encode_setup(Room snapshot) {
    snapshot.chat.clear();
    Writer w;
    room(w, snapshot);
    return w.ok ? std::move(w.bytes) : Bytes{};
}

Bytes encode(const Message &message) {
    Writer w;
    w.bytes.reserve(64);
    for (auto b : magic)
        w.number(b);
    const auto kind = static_cast<std::uint8_t>(message.payload.index() + 1);
    w.number(envelope_version(kind));
    w.number(std::uint16_t{});
    w.number(kind);
    w.number(std::uint8_t{});
    w.number(message.session);
    w.number(message.round);
    w.number(message.sender);
    w.number(message.sequence);
    std::visit([&](auto p) { body(w, p); }, message.payload);
    if (!w.ok || w.bytes.size() > max_frame)
        return {};
    w.bytes[6] = static_cast<std::uint8_t>(w.bytes.size());
    w.bytes[7] = static_cast<std::uint8_t>(w.bytes.size() >> 8);
    return std::move(w.bytes);
}

std::optional<Message> decode(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < header || prefix(bytes) != Reason::none || word(bytes, 6) != bytes.size() ||
        bytes[9] != 0)
        return {};
    Reader r{bytes.subspan(10)};
    Message m;
    fields(r, m.session, m.round, m.sender, m.sequence);
    select_payload(r, m.payload, bytes[8]);
    if (!r.ok || !r.bytes.empty())
        return {};
    return m;
}

bool Framer::append(std::span<const std::uint8_t> bytes) {
    if (failed())
        return false;
    if (bytes.size() > 8 * max_frame - data_.size()) {
        error_ = Reason::overloaded;
        return false;
    }
    data_.insert(data_.end(), bytes.begin(), bytes.end());
    return true;
}

std::optional<Message> Framer::take() {
    if (failed() || data_.size() < 9)
        return {};
    error_ = prefix(data_);
    if (failed())
        return {};
    const auto size = word(data_, 6);
    if (data_.size() < size)
        return {};
    auto message = decode(std::span{data_}.first(size));
    if (!message)
        error_ = Reason::malformed;
    data_.erase(data_.begin(), data_.begin() + size);
    return message;
}

} // namespace mcr::lan

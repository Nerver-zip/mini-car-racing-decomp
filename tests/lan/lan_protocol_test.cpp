#include "check.hpp"

#include "mcr/lan/digest.hpp"
#include "mcr/lan/protocol.hpp"

#include <algorithm>
#include <string>

namespace {
using namespace mcr::lan;

void fixtures() {
    // Independently transcribed little-endian fixtures. The same tests run
    // for each port, without a display, profile or game data.
    const Bytes input = {0x4d, 0x43, 0x52, 0x4c, 2,    0, 50, 0, 5, 0, 8, 7, 6, 5,    4, 3, 2,
                         1,    4,    3,    2,    1,    9, 0,  0, 0, 3, 0, 0, 0, 0x80, 1, 0, 0,
                         1,    0,    0,    1,    0xff, 1, 4,  0, 0, 0, 0, 0, 0, 0,    0, 0};
    const Message expected{0x0102030405060708ULL, 0x01020304, 9, 3, Input{384, {1, 256, 511, 4}}};
    REQUIRE(encode(expected) == input);
    auto m = decode(input);
    REQUIRE(m && m->session == expected.session && m->round == expected.round && m->sender == 9 &&
            m->sequence == 3 &&
            std::get<Input>(m->payload).buttons == std::get<Input>(expected.payload).buttons);
    auto retain = input;
    retain[34] = 0;
    retain[35] = 2;
    REQUIRE(decode(retain) &&
            std::get<Input>(decode(retain)->payload).buttons[0] == retain_controls);
    retain[34] = 1;
    REQUIRE(!decode(retain));
    // Protocol 2 (MCR-18) appends the arithmetic fingerprint after content.
    const Bytes hello = {0x4d, 0x43, 0x52, 0x4c, 2,    0,    60,   0,    1,    0,    1,   0,
                         0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
                         0,    0,    1,    0,    0,    0,    1,    0,    0,    0,    1,   0,
                         0,    0,    1,    2,    3,    4,    5,    6,    7,    8,    0x18, 0x17,
                         0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 1,    3,    'B',  0xc3, 0xa9, 12};
    REQUIRE(encode({1, 0, 0, 1,
                    Hello{{1, 1, 0x0807060504030201ULL, 0x1112131415161718ULL}, {{"Bé", 12}}}}) ==
            hello);
    REQUIRE(decode(hello) && std::get<Hello>(decode(hello)->payload).seats[0].name == "Bé");
    // A newer game still answers a version-one discovery query.
    const Bytes listing = {'M', 'C', 'R', 'L', 1, 0, 59,  0,   12, 0, 35,   0,    0, 0, 0,
                           0,   0,   0,   0,   0, 0, 0,   1,   0,  0, 0,    0,    0, 0, 0,
                           42,  0,   0,   0,   1, 0, 0,   0,   1,  0, 0,    0,    0, 0, 0,
                           0,   0,   0,   0,   0, 2, 'P', '1', 1,  3, 0x34, 0x12, 2, 0};
    REQUIRE(encode({35, 0, 1, 0, Listing{42, {1, 1, 0}, "P1", Mode::versus, 3, 0x1234, 2}}) ==
            listing);
    REQUIRE(decode(listing) && std::get<Listing>(decode(listing)->payload).version == 2);
    for (auto data : {input, hello, listing}) {
        for (std::size_t n = 0; n < data.size(); ++n)
            REQUIRE(!decode(std::span{data}.first(n)));
        data.push_back(0);
        REQUIRE(!decode(data));
        data[6]++;
        REQUIRE(!decode(data));
    }
    for (auto offset : {0, 4, 6, 8, 9, 34 + 1}) {
        auto damaged = input;
        damaged[offset] = 255;
        REQUIRE(!decode(damaged));
    }
    auto count = hello;
    count[54] = 5;
    REQUIRE(!decode(count));
    count = hello;
    count[55] = 255;
    REQUIRE(!decode(count));
    auto old = input;
    old[4] = 0;
    Framer version;
    REQUIRE(version.append(old) && !version.take() && version.error() == Reason::incompatible);

    Bytes stream = hello;
    stream.insert(stream.end(), input.begin(), input.end());
    for (std::size_t split = 0; split <= stream.size(); ++split) {
        Framer f;
        REQUIRE(f.append(std::span{stream}.first(split)));
        auto first = f.take();
        REQUIRE(bool(first) == (split >= hello.size()));
        REQUIRE(f.append(std::span{stream}.subspan(split)));
        if (!first)
            first = f.take();
        REQUIRE(first && encode(*first) == hello);
        auto second = f.take();
        REQUIRE(second && encode(*second) == input && !f.take() && !f.pending() && !f.failed());
    }
    Framer fragments;
    for (auto b : input)
        REQUIRE(fragments.append(std::span{&b, 1}));
    REQUIRE(fragments.take() && !fragments.failed());
    REQUIRE(!fragments.append(Bytes(8 * max_frame + 1)));
    REQUIRE(fragments.error() == Reason::overloaded);
}

void envelope() {
    Room room;
    room.settings = {Mode::keep, 2, 8, 0, 100, 100, true};
    for (std::uint8_t i = 0; i != max_drivers; ++i) {
        PeerId id = i + 1;
        room.peers.push_back({id, Phase::garage, true, true});
        Driver d;
        d.id = id;
        d.peer = id;
        d.identity = {std::string(max_name, 'A'), i};
        d.credits = 128000;
        d.points = -1;
        d.car.emplace().motor = 5;
        room.drivers.push_back(d);
    }
    room.chat.resize(max_lines, std::string(max_name + max_text + 2, 'X'));
    REQUIRE(valid(room));
    auto snapshot = State{8, room};
    for (auto p : std::vector<Payload>{snapshot, Request{1, {Op::chat, 1, 0, 0, "Bé!"}}, Loaded{6},
                                       Input{}, Bundle{{8, {1, 4}}, 0x34}, Check{0, {7, 8, 9, 10}},
                                       Vote{4, 8}, Bye{Reason::kicked}, Ping{}, Query{33},
                                       Listing{42, {}, "Test", Mode::capture, 8, 51234}}) {
        const auto bytes = encode({34, 2, 1, 4, p});
        REQUIRE(!bytes.empty() && bytes.size() <= max_frame);
        const auto parsed = decode(bytes);
        REQUIRE(parsed && encode(*parsed) == bytes);
    }
    // The last reason is accepted; one past it is not.
    REQUIRE(decode(encode({34, 2, 1, 4, Bye{Reason::eliminated}})));
    {
        auto bye = encode({34, 2, 1, 4, Bye{Reason::eliminated}});
        ++bye.back();
        REQUIRE(!decode(bye));
    }
    auto bytes = encode({1, 1, 1, 1, snapshot});
    // Try every single byte mutation through the reader, including counts,
    // lengths, Booleans and slot values. Accepted frames must be canonical.
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        auto test = bytes;
        test[i] ^= 0xff;
        if (auto m = decode(test))
            REQUIRE(encode(*m) == test);
    }
    REQUIRE(!encode({1, 1, 1, 1, State{1, room}}).size());
    for (int fault = 0; fault < 8; ++fault) {
        auto copy = room;
        auto &last = copy.drivers.back();
        switch (fault) {
        case 0:
            last.seat = 2;
            break;
        case 1:
            last.peer = 0;
            break;
        case 2:
            last.identity.emblem = 0;
            break;
        case 3:
            last.car->tires = 6;
            break;
        case 4:
            last.car->model = 8;
            break;
        case 5:
            copy.chat.emplace_back("overflow");
            break;
        case 6:
            copy.peers[0].connected = false;
            break;
        case 7:
            copy.settings.computers = 1;
            break;
        }
        REQUIRE(!valid(copy));
        REQUIRE(encode({1, 1, 1, 1, State{2, copy}}).empty());
    }
    REQUIRE(!valid(Seat{"", 0}) && !valid(Seat{"    ", 0}));
    REQUIRE(!valid_text("123", 2) && valid_text("😀", 4));
    for (const char *s : {"\n", "\x7f", "\x80", "\xc0\xaf", "\xe0\x80\x80", "\xed\xa0\x80",
                          "\xf4\x90\x80\x80", "\xe2\x80\xae", "\xf0\x80\x80", "\xf5\x81\x81\x81"})
        REQUIRE(!valid_text(s, max_text));
    REQUIRE(!valid(Action{Op::buy_item, 1, 8, 2}));
    REQUIRE(!valid(Action{Op::upgrade, 1, 9}));
    REQUIRE(!valid(Action{Op::chat, 1, 0, 0, std::string(max_text + 1, 'x')}));
    REQUIRE(compatible({}, {1, 1, 0}) == Reason::rules);
    REQUIRE(compatible({}, {rules_version, 0, 0}) == Reason::capabilities);
    REQUIRE(compatible({}, {rules_version, 1, 1}) == Reason::content);
    // MCR-18: builds whose simulation arithmetic differs are refused as
    // different simulation versions, and the field crosses the wire.
    REQUIRE(compatible({}, {rules_version, 1, 0, 0x7967d7a7d57ea149ULL}) == Reason::rules);
    REQUIRE(compatible({rules_version, 1, 5, 9}, {rules_version, 1, 5, 9}) == Reason::none);
    {
        const Message hello{1, 0, 2, 0, Hello{{rules_version, 1, 5, 0x0123456789abcdefULL}, {{"A", 1}}}};
        const auto decoded = decode(encode(hello));
        REQUIRE(decoded && std::get<Hello>(decoded->payload).compatibility.arithmetic ==
                               0x0123456789abcdefULL);
    }
    Hash h;
    h.add(std::uint32_t{0x04030201});
    Hash b;
    for (std::uint8_t i = 1; i <= 4; ++i)
        b.add(i);
    REQUIRE(h.value() == b.value() && h.value() == 0xbe7a5e775165785dULL);
}
} // namespace

int main() {
    fixtures();
    envelope();
}

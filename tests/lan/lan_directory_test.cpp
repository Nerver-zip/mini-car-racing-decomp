#include "check.hpp"
#include "mcr/lan/discovery.hpp"

using namespace mcr::lan;

int main() {
    Directory d;
    Message one{1, 0, host_id, 0, Listing{1, {}, "Test", Mode::versus, 3, 4567}};
    REQUIRE(!d.update(0, "a", one));
    REQUIRE(d.query(0, 1));
    REQUIRE(d.update(1, "a", one) && !d.update(2, "a", one));
    REQUIRE(d.games().size() == 1 && d.game(1)->seen == 1 && !d.game(2));
    REQUIRE(!d.query(45, 2));
    REQUIRE(d.query(600, 3));
    REQUIRE(!d.update(601, "a", one));
    auto current = one;
    auto &info = std::get<Listing>(current.payload);
    info.nonce = 3;
    REQUIRE(!d.update(601, "b", current));
    REQUIRE(d.update(601, "a", current));
    info.compatibility.content = 12;
    for (Generation i = 2; i <= Directory::capacity; ++i) {
        current.session = i;
        REQUIRE(d.update(602, "a", current) && d.game(i)->problem == Reason::content);
    }
    ++current.session;
    REQUIRE(!d.update(602, "a", current));
    REQUIRE(d.query(3001, 4) && d.games().size() == Directory::capacity - 1);
    REQUIRE(!d.query(3002, 5) && d.games().empty());
    REQUIRE(!d.update(3400, "a", one));
    info.nonce = 4;
    REQUIRE(!d.update(3601, "a", current));
    REQUIRE(d.query(3601, 5));
    info.nonce = 5;
    info.version = protocol_version + 1;
    const auto newer = decode(encode(current));
    REQUIRE(newer && d.update(3602, "a", *newer));
    REQUIRE(d.game(current.session)->problem == Reason::incompatible);
    // MCR-18: the frozen version-one listing omits the arithmetic
    // fingerprint, so a listed game is joinable until Hello compares it.
    Directory local({rules_version, lockstep, 0, 0x7967d7a7d57ea149ULL});
    REQUIRE(local.query(4000, 6));
    auto foreign = one;
    std::get<Listing>(foreign.payload).nonce = 6;
    std::get<Listing>(foreign.payload).compatibility.arithmetic = 0x1234;
    const auto wire = decode(encode(foreign));
    REQUIRE(wire && std::get<Listing>(wire->payload).compatibility.arithmetic == 0);
    REQUIRE(wire && local.update(4001, "c", *wire));
    REQUIRE(local.game(foreign.session)->problem == Reason::none);
}

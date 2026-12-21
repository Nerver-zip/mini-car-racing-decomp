#include "mcr/lan/discovery.hpp"

#include <algorithm>

namespace mcr::lan {

const Game *Directory::game(Generation id) const noexcept {
    auto i = std::ranges::find(games_, id, &Game::generation);
    return i == games_.end() ? nullptr : &*i;
}

std::optional<Message> Directory::query(std::uint64_t now, std::uint32_t nonce) {
    std::erase_if(games_, [&](const Game &g) { return now - g.seen >= expiry_ms; });
    if (!nonce || (nonce_ && now - sent_ < refresh_ms))
        return {};
    nonce_ = nonce;
    sent_ = now;
    return Message{0, 0, 0, 0, Query{nonce}};
}

bool Directory::update(std::uint64_t now, const std::string &from, const Message &m) {
    const auto *listing = std::get_if<Listing>(&m.payload);
    if (!listing || !m.session || m.round || m.sender != host_id || m.sequence || !nonce_ ||
        listing->nonce != nonce_ || now - sent_ >= refresh_ms || !listing->port ||
        !listing->humans || listing->humans > max_drivers || listing->mode > Mode::keep ||
        !valid(Seat{listing->name, 0}) || from.empty())
        return false;
    // Listings do not carry the arithmetic fingerprint; Hello checks it.
    auto advertised = listing->compatibility;
    advertised.arithmetic = compatibility_.arithmetic;
    advertised.game = compatibility_.game; // Hello compares the exact version.
    const auto problem = listing->version == protocol_version
                             ? compatible(compatibility_, advertised)
                             : Reason::incompatible;
    auto it = std::ranges::find(games_, m.session, &Game::generation);
    if (it == games_.end()) {
        if (games_.size() >= capacity)
            return false;
        games_.push_back({m.session, from, *listing, problem, now});
    } else {
        if (it->address != from || it->info.port != listing->port || it->info.nonce == nonce_)
            return false;
        it->info = *listing;
        it->seen = now;
        it->problem = problem;
    }
    return true;
}

} // namespace mcr::lan

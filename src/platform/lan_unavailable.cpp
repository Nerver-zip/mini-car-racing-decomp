#include "mcr/platform/lan.hpp"

namespace mcr::platform {
std::vector<LanInterface> lan_interfaces() { return {}; }
lan::Generation new_lan_generation() { return 0; }
struct LanEndpoint::Impl {
    lan::Directory directory;
};
LanEndpoint::LanEndpoint(lan::Session &) : impl_(std::make_unique<Impl>()) {}
LanEndpoint::~LanEndpoint() = default;
bool LanEndpoint::browse(const LanInterface &, std::uint16_t) { return false; }
bool LanEndpoint::create(lan::Generation, std::uint32_t, const std::vector<lan::Seat> &,
                         std::uint16_t) {
    return false;
}
bool LanEndpoint::join(lan::Generation, const std::vector<lan::Seat> &) { return false; }
void LanEndpoint::pump() {}
void LanEndpoint::stop(lan::Reason) {}
const lan::Directory &LanEndpoint::directory() const noexcept { return impl_->directory; }
lan::Reason LanEndpoint::problem() const noexcept { return lan::Reason::unavailable; }
NetworkStats LanEndpoint::stats() const noexcept { return {}; }
std::uint16_t LanEndpoint::port() const noexcept { return 0; }
std::uint16_t LanEndpoint::game_port() const noexcept { return 0; }
} // namespace mcr::platform

#pragma once

#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/lan/session.hpp"
#include "mcr/render/frontend_steps.hpp"

#include <functional>
#include <mutex>

namespace mcr::app {

// The menu retains the transport. The drive loop can pump it and temporarily
// return the window for a synchronized pause without owning either service.
// During the race a second thread also services the session, so that a slow
// or stopped picture on one computer does not hold up the others. Whoever
// touches the session or the transport then holds `access`.
struct LanDrive {
    lan::Session &session;
    std::function<void()> pump;     // transport and menu state, window thread only
    std::function<void()> exchange; // transport alone
    std::function<NativeDrivePauseChoice(const render::FrontendBackdrop &)> panel;
    std::mutex access{};
};

// Service the same endpoint between synchronous DAT and GL operations.
// Loading a large level or eight models must not starve the other peers.
inline void pump_lan_loading(FrontendRaceRecord *record) {
    if (record && record->network && record->network->drive)
        record->network->drive->pump();
}
} // namespace mcr::app

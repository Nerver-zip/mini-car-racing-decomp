#pragma once

#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/lan/session.hpp"
#include "mcr/render/frontend_steps.hpp"

#include <functional>

namespace mcr::app {

// The menu retains the transport. The drive loop can pump it and temporarily
// return the window for a synchronized pause without owning either service.
struct LanDrive {
    lan::Session &session;
    std::function<void()> pump;
    std::function<NativeDrivePauseChoice(const render::FrontendBackdrop &)> panel;
};

// Service the same endpoint between synchronous DAT and GL operations.
// Loading a large level or eight models must not starve the other peers.
inline void pump_lan_loading(FrontendRaceRecord *record) {
    if (record && record->network && record->network->drive)
        record->network->drive->pump();
}
} // namespace mcr::app

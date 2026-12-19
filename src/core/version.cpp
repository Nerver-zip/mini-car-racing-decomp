#include "mcr/core/version.hpp"

namespace mcr {

// Set by package builds (cmake -DMCR_BUILD_REVISION=).
#ifndef MCR_BUILD_REVISION
#define MCR_BUILD_REVISION ""
#endif

std::string_view game_version() noexcept { return MCR_GAME_VERSION; }
std::string_view build_revision() noexcept { return MCR_BUILD_REVISION; }
std::string_view project_version() noexcept {
    return sizeof(MCR_BUILD_REVISION) > 1 ? MCR_GAME_VERSION "+" MCR_BUILD_REVISION
                                          : MCR_GAME_VERSION;
}

std::string_view build_target() noexcept {
#if defined(_WIN32)
#define MCR_TARGET_OS "windows"
#elif defined(__linux__)
#define MCR_TARGET_OS "linux"
#else
#define MCR_TARGET_OS "other"
#endif
#if defined(__x86_64__) || defined(_M_X64)
    return MCR_TARGET_OS "-x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return MCR_TARGET_OS "-aarch64";
#else
    return MCR_TARGET_OS "-unknown";
#endif
}

} // namespace mcr

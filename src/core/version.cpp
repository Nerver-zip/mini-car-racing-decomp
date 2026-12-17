#include "mcr/core/version.hpp"

namespace mcr {

// MCR_BUILD_REVISION is set by package builds (cmake -DMCR_BUILD_REVISION=).
#ifdef MCR_BUILD_REVISION
std::string_view project_version() noexcept { return "0.1.0-research+" MCR_BUILD_REVISION; }
#else
std::string_view project_version() noexcept { return "0.1.0-research"; }
#endif

} // namespace mcr

#include "mcr/core/version.hpp"

#include <algorithm>

int main() {
    const auto version = mcr::game_version();
    const auto full = mcr::project_version();
    // Releases are ordered by MAJOR.MINOR.PATCH; a revision only follows "+".
    const bool ordered = std::count(version.begin(), version.end(), '.') >= 2 &&
                         version.find('+') == std::string_view::npos && version.front() >= '0' &&
                         version.front() <= '9';
    const bool revision = mcr::build_revision().empty()
                              ? full == version
                              : full.starts_with(version) && full[version.size()] == '+' &&
                                    full.ends_with(mcr::build_revision());
    return ordered && revision && mcr::build_target().find('-') != std::string_view::npos ? 0 : 1;
}

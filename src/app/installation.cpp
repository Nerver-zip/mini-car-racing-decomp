#include "mcr/app/installation.hpp"

namespace mcr::app {

std::optional<InstallationPaths> managed_installation(const std::filesystem::path &directory) {
    const auto component = directory.parent_path();
    const auto kind = component.filename();
    if (kind != "game" && kind != "launcher")
        return std::nullopt;
    const InstallationPaths paths{component.parent_path()};
    std::error_code error;
    if (!std::filesystem::is_regular_file(paths.record(), error))
        return std::nullopt;
    return paths;
}

} // namespace mcr::app

#include "mcr/core/version.hpp"

#include <string_view>

int main() {
    const auto version = mcr::project_version();
    if (version.empty() || version.find("research") == std::string_view::npos) {
        return 1;
    }
    return 0;
}


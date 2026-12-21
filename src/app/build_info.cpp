#include "mcr/app/build_info.hpp"
#include "mcr/app/enhancements.hpp"

#include "mcr/core/version.hpp"
#include "mcr/lan/protocol.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include <iomanip>
#include <sstream>

namespace mcr::app {

std::string build_info() {
    // Every value is a number or a plain token, so nothing needs escaping.
    std::ostringstream out;
    out << "{\"component\":\"game\",\"version\":\"" << game_version() << "\",\"revision\":\""
        << build_revision() << "\",\"target\":\"" << build_target()
        << "\",\"profile_schema\":" << profile_schema << ",\"features\":[";
    bool first = true;
    for (const auto &feature : feature_definitions) {
        if (!first)
            out << ',';
        first = false;
        out << '"' << feature.key << '"';
    }
    for (const auto capability : launch_capabilities)
        out << ",\"" << capability << '"';
    out << ']' << ",\"lan\":{\"rules\":" << lan::rules_version
        << ",\"protocol\":" << lan::protocol_version << ",\"arithmetic\":\"" << std::hex
        << std::setw(16) << std::setfill('0') << simulation::dmath::arithmetic_fingerprint()
        << "\"}}";
    return out.str();
}

} // namespace mcr::app

#include "script.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace mcr::app::drive {

namespace {

[[nodiscard]] std::vector<ScriptedInputSpan> load_qa_input_script() {
    std::vector<ScriptedInputSpan> spans;
    const char *path = std::getenv("MCR_QA_INPUT_SCRIPT");
    if (path == nullptr || *path == '\0') return spans;
    std::ifstream file(path);
    if (!file) throw std::runtime_error("could not open QA input script");
    ScriptedInputSpan span;
    while (file >> span.start >> span.end >> span.mask) spans.push_back(span);
    if (!file.eof() || spans.empty()) {
        throw std::runtime_error("QA input script is malformed");
    }
    return spans;
}

// QA only: "race:tick,race:tick"; races count from 1, ticks from the race load.
[[nodiscard]] std::vector<std::array<std::uint64_t, 2U>> load_qa_race_ticks(const char *variable) {
    std::vector<std::array<std::uint64_t, 2U>> ticks;
    const char *text = std::getenv(variable);
    if (text == nullptr || *text == '\0') return ticks;
    std::istringstream stream(text);
    std::array<std::uint64_t, 2U> entry{};
    char separator{};
    while (stream >> entry[0] >> separator >> entry[1] && separator == ':') {
        ticks.push_back(entry);
        if (!(stream >> separator)) return ticks;
        if (separator != ',') break;
    }
    throw std::runtime_error("QA race capture ticks are malformed");
}

[[nodiscard]] unsigned scripted_mask(const std::vector<ScriptedInputSpan> &spans,
                                     std::uint64_t tick) noexcept {
    unsigned mask = 0U;
    for (const auto &span : spans) {
        if (tick >= span.start && tick < span.end) mask |= span.mask;
    }
    return mask;
}

[[nodiscard]] simulation::OriginalVehicleInput
scripted_input(const std::vector<ScriptedInputSpan> &spans, std::uint64_t tick) noexcept {
    const unsigned mask = scripted_mask(spans, tick);
    return simulation::original_input_from_drive_keys((mask & 4U) != 0U, (mask & 8U) != 0U,
                                                      (mask & 1U) != 0U, (mask & 2U) != 0U);
}

} // namespace

void InputScript::load(bool enabled, bool versus) {
    if (enabled) inputs = load_qa_input_script();
    grid_stride = versus && !inputs.empty() && std::getenv("MCR_QA_VERSUS_STRIDE20") != nullptr;
    if (!inputs.empty()) {
        captures = load_qa_race_ticks("MCR_QA_RACE_CAPTURE_TICKS");
        pauses = load_qa_race_ticks("MCR_QA_RACE_PAUSE_TICKS");
        capture_only = versus && !captures.empty() &&
                       std::getenv("MCR_QA_RENDER_ONLY_CAPTURE_TICKS") != nullptr;
    }
    // Later race attempts than this receive no scripted input.
    if (const char *text = std::getenv("MCR_QA_INPUT_RACES"))
        max_attempts = std::strtoull(text, nullptr, 10);
}

void InputScript::advance(simulation::OriginalVehicleInput &input) {
    if (inputs.empty()) return;
    input = scripted_input(inputs, tick++);
    if (max_attempts && attempt > max_attempts) input = {};
    const RaceTick point{attempt, tick - 1U};
    capture_due = std::find(captures.begin(), captures.end(), point) != captures.end();
    pause_due = std::find(pauses.begin(), pauses.end(), point) != pauses.end();
}

unsigned InputScript::current_mask() const {
    if (inputs.empty() || !tick || (max_attempts && attempt > max_attempts)) return 0U;
    return scripted_mask(inputs, tick - 1U);
}

} // namespace mcr::app::drive

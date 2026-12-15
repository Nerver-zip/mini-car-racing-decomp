#include "mcr/app/championship_input.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>

namespace {

int failures{};

void check(bool condition, const char* message) {
    if (condition) return;
    std::cerr << "FAIL: " << message << '\n';
    ++failures;
}

bool near(float a, float b) {
    return std::fabs(a - b) < 0.00001F;
}

struct DummySource final : mcr::simulation::RaceCommandSource {
    mcr::simulation::OriginalVehicleInput command(
        mcr::simulation::RaceObservation) override {
        return {};
    }
};

} // namespace

int main() {
    using namespace mcr::app;
    using mcr::simulation::RaceRequest;

    static_assert(championship_input_sample_tick(0));
    static_assert(championship_input_sample_tick(6));
    static_assert(!championship_input_sample_tick(5));
    static_assert(!championship_input_sample_tick(-1));

    // Participants 0 and 1 drive race rows 5 and 2, using the bindings from
    // driver profiles 3 and 1. The nonlocal rows model CPU-controlled cars.
    ChampionshipLocalInputMap local_inputs{};
    local_inputs[0] = {5U, 3U};
    local_inputs[1] = {2U, 1U};
    std::array<ChampionshipDriverBindingSet, 8U> bindings{};
    bindings[3] = {10U, 11U, 12U, 13U, 40U, 41U, 42U, 43U, 44U};
    bindings[1] = {20U, 21U, 22U, 23U, 50U, 51U, 52U, 53U, 54U};

    std::array<RaceRequest, 8U> requests{};
    DummySource cpu_source;
    requests[0].input = {0.25F, -0.5F, 7U};
    requests[0].source = &cpu_source;
    requests[0].clear_contact = true;
    requests[7].input = {-0.25F, 0.5F, 9U};
    requests[7].source = &cpu_source;
    requests[7].clear_contact = true;

    // Both local keyboards are held simultaneously. Participant 0 presses up
    // and right; participant 1 presses down and left.
    constexpr std::array<std::uint16_t, 6U> held{10U, 12U, 21U, 23U, 42U, 51U};
    check(!sample_championship_local_inputs(5, held, local_inputs, bindings, requests),
          "non-sample tick does not update requests");
    check(requests[5].input.throttle == 0.0F && requests[2].input.throttle == 0.0F,
          "non-sample tick leaves local requests latched");
    check(requests[0].input.buttons == 7U && requests[0].source == &cpu_source &&
              requests[0].clear_contact,
          "nonlocal request remains intact between samples");

    check(sample_championship_local_inputs(6, held, local_inputs, bindings, requests),
          "sample tick accepts simultaneous local controls");
    check(near(requests[5].input.steering, 1.0F) &&
              near(requests[5].input.throttle, 1.0F) &&
              requests[5].input.buttons == 1U && requests[5].source == nullptr &&
              !requests[5].clear_contact,
          "participant 0 maps through its ID to row 5 and profile 3, including front action");
    check(near(requests[2].input.steering, -1.0F) &&
              near(requests[2].input.throttle, -1.0F) &&
              requests[2].input.buttons == 16U && requests[2].source == nullptr,
          "participant 1 maps through its ID to row 2 and profile 1, including rear action");
    check(requests[0].input.buttons == 7U && requests[0].source == &cpu_source &&
              requests[0].clear_contact && requests[7].input.buttons == 9U &&
              requests[7].source == &cpu_source,
          "mapped locals do not overwrite unmapped CPU rows");

    // Releasing the keys is observed at the next shared six-tick boundary;
    // an action-key binding alone does not become a drive control.
    constexpr std::array<std::uint16_t, 1U> action_only{40U};
    check(!sample_championship_local_inputs(7, action_only, local_inputs, bindings, requests),
          "between-sample release does not change latched controls");
    check(near(requests[5].input.throttle, 1.0F),
          "sampled input stays latched until the next six-tick boundary");
    check(sample_championship_local_inputs(12, action_only, local_inputs, bindings, requests),
          "next shared boundary samples releases");
    check(requests[5].input.steering == 0.0F && requests[5].input.throttle == 0.0F &&
              requests[5].input.buttons == 8U &&
              requests[2].input.steering == 0.0F && requests[2].input.throttle == 0.0F,
          "released drive keys clear and held action maps to extra button bit");

    // Same-key opposite bindings contribute both directions and cancel with
    // the original arithmetic. An unbound zero scancode never fires.
    bindings[3][0] = 60U;
    bindings[3][1] = 60U;
    bindings[3][2] = 60U;
    bindings[3][3] = 60U;
    constexpr std::array<std::uint16_t, 1U> aliased{60U};
    check(sample_championship_local_inputs(18, aliased, local_inputs, bindings, requests),
          "aliased binding can be sampled");
    check(requests[5].input.steering == 0.0F && requests[5].input.throttle == 0.0F,
          "opposite controls on the same key cancel");

    // Invalid bindings/rows and absent local participants are ignored without
    // taking down the rest of the valid local input map.
    local_inputs[2] = {6U, 99U};
    local_inputs[3] = {99U, 4U};
    requests[6].input = {0.75F, 0.5F, 3U};
    constexpr std::array<std::uint16_t, 0U> none{};
    check(sample_championship_local_inputs(24, none, local_inputs, bindings, requests),
          "invalid extra map entries do not block valid sample pass");
    check(requests[6].input.steering == 0.75F && requests[6].input.throttle == 0.5F &&
              requests[6].input.buttons == 3U,
          "invalid row or profile references are ignored");

    requests[2].input = {0.5F, -0.5F, 7U};
    constexpr std::array<std::uint16_t, 1U> zero_scancode{0U};
    check(sample_championship_local_inputs(30, zero_scancode, local_inputs, bindings, requests),
          "zero scancode sample is accepted");
    check(requests[2].input.steering == 0.0F && requests[2].input.throttle == 0.0F &&
              requests[2].input.buttons == 0U,
          "unbound scancode zero is ignored");

    if (failures != 0) return 1;
    std::cout << "championship local input checks passed\n";
    return 0;
}

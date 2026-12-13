// MCR-13 car-to-car collision inputs derived from the model data
// (include/mcr/simulation/vehicle_collision_extents.hpp).
//
// Ground truth: the car snapshots of the purchased-upgrade runs (fun_upgrade_car.bin,
// car bytes 0x800..0x80c and 0xaa8, tick 504) in analysis/raw/qa-harness/mcr13-upgrade-*.
// The bit patterns below were read from those files. The asset-free checks use the
// captured lateral bounds in 1/2560 units (recovered exactly from the captured floats)
// and the longitudinal span; the longitudinal midpoint cancels, so only the span is
// identified by the capture. The asset-gated checks (argv[1] = canonical datfile.dat)
// rebuild the bounds from the DAT vertices and require bit equality with the capture.

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

constexpr std::uint32_t canonical_dat_size = 475009693U;

int failures = 0;

void check(bool ok, const std::string& label) {
    if (!ok) {
        std::cerr << "FAIL: " << label << "\n";
        ++failures;
    }
}

struct CapturedRun {
    const char* run;
    std::size_t model;
    int engine;
    int tire;
    int armor;
    std::uint32_t nominal_bits;                    // +0xaa8
    std::array<std::uint32_t, 4> extent_bits;      // +0x800, +0x804, +0x808, +0x80c
};

// The twelve purchased-upgrade runs (levels as in MCR-13-UPGRADE-FORMULAS.md).
constexpr std::array<CapturedRun, 12> kCapturedRuns{{
    {"mcr13-upgrade-m0-111-control", 0, 1, 1, 1, 0x401678b2U, {0xbd38e355U, 0x3d39db24U, 0xbdb6b5c3U, 0x3db6b5c3U}},
    {"mcr13-upgrade-m0-222", 0, 2, 2, 2, 0x401d8a15U, {0xbd38e355U, 0x3d39db24U, 0xbdb6b5c3U, 0x3db6b5c3U}},
    {"mcr13-upgrade-m0-333-gap4", 0, 3, 3, 3, 0x402513b7U, {0xbd38e355U, 0x3d39db24U, 0xbdb6b5c3U, 0x3db6b5c3U}},
    {"mcr13-upgrade-m0-555", 0, 5, 5, 5, 0x4035a30eU, {0xbd38e355U, 0x3d39db24U, 0xbdb6b5c3U, 0x3db6b5c3U}},
    {"mcr13-upgrade-m0-235", 0, 2, 3, 5, 0x401d8a15U, {0xbd38e355U, 0x3d39db24U, 0xbdb6b5c3U, 0x3db6b5c3U}},
    {"mcr13-upgrade-m2-523", 2, 5, 2, 3, 0x40720cb4U, {0xbd77cedaU, 0x3d76d70bU, 0xbe198c8cU, 0x3e198c8cU}},
    {"mcr13-upgrade-m1-412", 1, 4, 1, 2, 0x404630edU, {0xbd58d4feU, 0x3d59cccdU, 0xbdfab647U, 0x3dfab646U}},
    {"mcr13-upgrade-m3-143", 3, 1, 4, 3, 0x402c8319U, {0xbd76d70bU, 0x3d77cedaU, 0xbe0b4561U, 0x3e0b4561U}},
    {"mcr13-upgrade-m5-324", 5, 3, 2, 4, 0x406762f5U, {0xbd701064U, 0x3d720000U, 0xbe1287f0U, 0x3e1287f0U}},
    {"mcr13-upgrade-m7-531", 7, 5, 3, 1, 0x408f08dfU, {0xbd81b646U, 0x3d82ae15U, 0xbe0a0f9eU, 0x3e0a0f9eU}},
    {"mcr13-upgrade-m4-241", 4, 2, 4, 1, 0x403ec3a8U, {0xbd675a1dU, 0x3d6c3127U, 0xbe0b8354U, 0x3e0b8354U}},
    {"mcr13-upgrade-m6-413", 6, 4, 1, 3, 0x4079721aU, {0xbd859581U, 0x3d861169U, 0xbe0ec7afU, 0x3e0ec7afU}},
}};

// Lateral bounds (1/2560 units) recovered from each model's captured extents, and the
// longitudinal span in the same units. Only the span is identified by the capture.
struct ModelBounds {
    std::int32_t min_x;
    std::int32_t max_x;
    std::int32_t span_y;
};
constexpr std::array<ModelBounds, 8> kModelBounds{{
    {-191, 192, 755},   // model 0 Micro
    {-224, 225, 1036},  // model 1
    {-256, 255, 1269},  // model 2 Streetcruiser
    {-255, 256, 1151},  // model 3
    {-239, 244, 1153},  // model 4 Transporter (Van)
    {-248, 250, 1211},  // model 5
    {-276, 277, 1180},  // model 6
    {-268, 270, 1141},  // model 7
}};

std::uint32_t bits_of(float value) noexcept { return std::bit_cast<std::uint32_t>(value); }

// float(int * 1/2560), the FUN_00417950 conversion (fild, fmul 0x45c628, fstp).
float unit_to_float(std::int32_t units) noexcept {
    return static_cast<float>(static_cast<long double>(units) *
                              static_cast<long double>(0.000390625F));
}

std::array<float, 4U> extents_from_units(const ModelBounds& bounds) {
    // Longitudinal bounds: symmetric about the origin, with the odd span split as
    // (-(span/2), span - span/2). The midpoint then cancels to a fraction of an LSB.
    const std::int32_t min_y = -(bounds.span_y / 2);
    const std::int32_t max_y = bounds.span_y - bounds.span_y / 2;
    const auto extents = original_collision_extents_from_bounds(
        unit_to_float(bounds.min_x), unit_to_float(bounds.max_x), unit_to_float(min_y),
        unit_to_float(max_y));
    return extents.value_or(std::array<float, 4U>{});
}

void test_extents_asset_free() {
    double worst = 0.0;
    for (std::size_t model = 0; model < kModelBounds.size(); ++model) {
        const auto& bounds = kModelBounds[model];
        const auto derived = extents_from_units(bounds);
        // Find the captured row of this model (all rows of one model share the extents).
        const CapturedRun* row = nullptr;
        for (const auto& run : kCapturedRuns) {
            if (run.model == model) { row = &run; break; }
        }
        check(row != nullptr, "captured row for model");
        if (row == nullptr) continue;
        for (std::size_t i = 0; i < 4U; ++i) {
            const double captured = std::bit_cast<float>(row->extent_bits[i]);
            const double error = std::fabs(static_cast<double>(derived[i]) - captured);
            worst = std::max(worst, error);
        }
        // Lateral extents are exact (the units are recovered from the captured floats).
        check(bits_of(derived[0]) == row->extent_bits[0], "lateral min bits");
        check(bits_of(derived[1]) == row->extent_bits[1], "lateral max bits");
        check(std::fabs(static_cast<double>(derived[2]) -
                        std::bit_cast<float>(row->extent_bits[2])) <= 1.0e-7,
              "longitudinal min within one 1e-7");
        check(std::fabs(static_cast<double>(derived[3]) -
                        std::bit_cast<float>(row->extent_bits[3])) <= 1.0e-7,
              "longitudinal max within one 1e-7");
    }
    std::cout << "extents asset-free worst abs error " << worst << "\n";
    check(worst <= 1.0e-7, "asset-free extents within tolerance");
}

void test_nominal_speed_matches_capture() {
    for (const auto& run : kCapturedRuns) {
        const auto params = OriginalVehicleParameters::from_model_index(
            run.model, run.engine, run.tire, run.armor);
        check(bits_of(params.nominal_speed) == run.nominal_bits, run.run);
    }
}

void test_inputs_and_rejections() {
    const auto derived = extents_from_units(kModelBounds[2]);
    FunCollisionInputs inputs;
    inputs.extents = derived;
    inputs.mass = 3.78202534F;  // +0xaa8 of model 2 at levels 5/2/3
    check(inputs.valid(), "derived extents and nominal speed form valid inputs");
    check(derived[0] < 0.0F && derived[1] > 0.0F && derived[2] < 0.0F && derived[3] > 0.0F,
          "extent signs (lateral and longitudinal straddle the origin)");

    const float nan = std::numeric_limits<float>::quiet_NaN();
    check(!original_collision_extents_from_bounds(nan, 1.0F, -1.0F, 1.0F).has_value(),
          "NaN bound rejected");
    check(!original_collision_extents_from_bounds(-1.0F, 1.0F, nan, 1.0F).has_value(),
          "NaN longitudinal bound rejected");
}

// ---- Asset-gated: rebuild the extents from the DAT vertices ----

bool read_bytes(std::ifstream& file, std::uint64_t offset, std::vector<std::byte>& out) {
    file.clear();
    file.seekg(static_cast<std::streamoff>(offset));
    return static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()),
                                       static_cast<std::streamsize>(out.size())));
}

int run_asset_checks(const std::filesystem::path& path) {
    std::size_t pairs_checked = 0;
    std::size_t pairs_exact = 0;
    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, canonical_dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (index == nullptr) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }
    for (std::size_t model = 0; model < mcr::formats::asphalt_duell_vehicle_model_count; ++model) {
        const CapturedRun* row = nullptr;
        for (const auto& run : kCapturedRuns) {
            if (run.model == model) { row = &run; break; }
        }
        if (row == nullptr) continue;
        for (std::int32_t variant = 0;
             variant < static_cast<std::int32_t>(mcr::formats::asphalt_duell_vehicle_variant_count);
             ++variant) {
            const auto resource_id = mcr::formats::asphalt_duell_vehicle_model_resource_id(model, variant);
            const auto extent = resource_id ? index->entry(*resource_id) : std::nullopt;
            if (!extent || extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size) {
                check(false, "vehicle resource extent");
                continue;
            }
            std::vector<std::byte> bytes(extent->length);
            check(read_bytes(file, extent->offset, bytes), "vehicle resource read");
            const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(bytes);
            const auto* payload = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
            if (payload == nullptr) {
                check(false, "vehicle payload decode");
                continue;
            }
            const auto extents = original_vehicle_collision_extents(*payload);
            if (!extents) {
                check(false, "vehicle payload yields extents");
                continue;
            }
            bool exact = true;
            for (std::size_t i = 0; i < 4U; ++i) {
                exact = exact && bits_of((*extents)[i]) == row->extent_bits[i];
            }
            // Every variant is compared; variant 8 is the viewer's canonical variant.
            ++pairs_checked;
            if (exact) ++pairs_exact;
            check(exact, "extents bit-exact (model " + std::to_string(model) + " variant " +
                             std::to_string(variant) + ")");

            const auto params = OriginalVehicleParameters::from_model_index(model, row->engine, row->tire, row->armor);
            if (model == 0U && variant == 8) {
                auto emitter_params = params;
                check(apply_original_model_collision_ellipse(emitter_params, *payload) &&
                      emitter_params.low_health_emitter_local.has_value() &&
                      bits_of((*emitter_params.low_health_emitter_local)[0]) == 0xbd7fcb44U &&
                      bits_of((*emitter_params.low_health_emitter_local)[1]) == 0U &&
                      bits_of((*emitter_params.low_health_emitter_local)[2]) == 0x3d4ccccdU,
                      "model-0 plume emitter matches original r121 capture");
            }
            const auto inputs = original_vehicle_collision_inputs(*payload, params);
            check(inputs.has_value() && inputs->valid(), "pass inputs from payload and parameters");
            if (inputs && variant == 8) {
                check(bits_of(inputs->mass) == row->nominal_bits, "pass mass is +0xaa8 (nominal speed)");
            }
        }
    }
    std::cout << "asset extents bit-exact for " << pairs_exact << " of " << pairs_checked
              << " model/variant pairs\n";
    return failures == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    test_extents_asset_free();
    test_nominal_speed_matches_capture();
    test_inputs_and_rejections();

    if (argc == 2) {
        const std::filesystem::path path(argv[1]);
        std::error_code error;
        if (!std::filesystem::exists(path, error) && !error) {
            std::cout << "SKIP: canonical DAT is absent\n";
            return 77;
        }
        if (error || std::filesystem::file_size(path, error) != canonical_dat_size || error) {
            std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
            return 1;
        }
        run_asset_checks(path);
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "vehicle collision extents checks passed\n";
    return 0;
}

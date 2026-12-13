// Model centre (field_7dc) of every vehicle model, computed from the canonical DAT by
// original_model_contact_anchors. The render anchor (+0xb68) is pos - forward * field_7dc
// (FUN_0040b9c0 0x40bada..0x40bb17; MCR-13 round 23). Requires the canonical DAT (argv[1]);
// exits with status 77 when it is absent.
//
// Observed (round 23): the Original's destroyed car in the standoff runs is the default
// model 0 (no vehicle selector step). Its implied centre from mcr13-x2-slot14-pix-a
// (pos y -2.4392135 minus anchor y -2.4856520) is 0.046438, equal to the model-0 value
// below. Models 1..7 are native values from the same formula; only model 0 is checked
// against an Original observation.

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <vector>

namespace {

constexpr std::uintmax_t dat_size = 475009693U;
constexpr std::int32_t canonical_variant = 8;

struct Expected {
    std::size_t model;
    std::uint32_t centre_bits;
};

// float32 bit patterns of field_7dc for models 0..7 (canonical variant 8 and default variant -1).
constexpr std::array<Expected, 8> expected_centres{{
    {0U, 0x3d3e3646U},
    {1U, 0x3d4c3f7eU},
    {2U, 0x3d2cc9bbU},
    {3U, 0x3d3c46a8U},
    {4U, 0x3d794290U},
    {5U, 0x3d421581U},
    {6U, 0x3d701064U},
    {7U, 0x3d864f5dU},
}};

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != dat_size || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }

    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }

    int failures = 0;
    for (const auto& expected : expected_centres) {
        std::array<std::optional<mcr::simulation::OriginalVehicleContactAnchors>, 2> anchors{};
        const std::array<std::int32_t, 2> variants{canonical_variant,
                                                   mcr::formats::asphalt_duell_default_vehicle_variant};
        for (std::size_t v = 0; v < variants.size(); ++v) {
            const auto resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(
                expected.model, variants[v]);
            if (!resource) {
                std::cerr << "FAIL: model " << expected.model << " has no resource\n";
                return 1;
            }
            const auto extent = index->entry(*resource);
            if (!extent || extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size) {
                std::cerr << "FAIL: model " << expected.model << " extent\n";
                return 1;
            }
            std::vector<std::byte> bytes(extent->length);
            file.clear();
            file.seekg(static_cast<std::streamoff>(extent->offset));
            if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
                std::cerr << "FAIL: model " << expected.model << " read\n";
                return 1;
            }
            const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(bytes);
            const auto* view = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
            if (!view) {
                std::cerr << "FAIL: model " << expected.model << " decode\n";
                return 1;
            }
            anchors[v] = mcr::simulation::original_model_contact_anchors(*view);
            if (!anchors[v]) {
                std::cerr << "FAIL: model " << expected.model << " contact anchors\n";
                return 1;
            }
            const auto bits = std::bit_cast<std::uint32_t>(anchors[v]->center_offset);
            if (bits != expected.centre_bits) {
                std::cerr << "FAIL: model " << expected.model << " variant " << variants[v]
                          << " centre bits 0x" << std::hex << bits << " expected 0x"
                          << expected.centre_bits << std::dec << "\n";
                ++failures;
            }
        }
        // The variant only selects the colour resource; the geometry, and so the centre, is shared.
        if (anchors[0] && anchors[1] &&
            std::bit_cast<std::uint32_t>(anchors[0]->center_offset) !=
                std::bit_cast<std::uint32_t>(anchors[1]->center_offset)) {
            std::cerr << "FAIL: model " << expected.model << " centre differs between variants\n";
            ++failures;
        }
    }

    // Original observation (model 0, mcr13-x2-slot14-pix-a): implied centre 0.046438.
    constexpr float observed_model0_centre = 0.046438F;
    const float model0_centre = std::bit_cast<float>(expected_centres[0].centre_bits);
    if (std::fabs(model0_centre - observed_model0_centre) > 1e-6F) {
        std::cerr << "FAIL: model 0 centre " << model0_centre << " differs from the observed "
                  << observed_model0_centre << "\n";
        ++failures;
    }

    if (failures != 0) {
        std::cerr << "fun_model_centre_asset_test: " << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "fun_model_centre_asset_test passed\n";
    return 0;
}

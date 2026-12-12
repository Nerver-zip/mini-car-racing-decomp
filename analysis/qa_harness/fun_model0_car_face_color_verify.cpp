// Verify the pinned model-0 race loader colors against captured Original faces.
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/render/vehicle_mesh.hpp"
#include <cstddef>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

static std::vector<std::byte> read(const char* path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("missing input");
    const auto size = input.tellg();
    if (size < 0) throw std::runtime_error("invalid input size");
    std::vector<std::byte> data(static_cast<std::size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(data.data()), size)) throw std::runtime_error("truncated input");
    return data;
}
int main(int argc, char** argv) try {
    if (argc != 4) throw std::runtime_error("usage: verifier dat274.bin frame504-faces.bin frame544-faces.bin");
    const auto encoded = read(argv[1]);
    const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(encoded);
    const auto* payload = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (!payload || payload->face_count != 132) throw std::runtime_error("unexpected mesh");
    auto prepared = mcr::render::prepare_vehicle_mesh(*payload);
    auto* mesh = std::get_if<mcr::render::VehicleMesh>(&prepared);
    if (!mesh || !mcr::render::apply_original_vehicle_race_face_colors(*mesh, *payload, 0U))
        throw std::runtime_error("model-0 face-color substitution failed");
    unsigned mismatches = 0;
    for (int frame = 2; frame < 4; ++frame) {
        const auto captured = read(argv[frame]);
        if (captured.size() < 132U * 52U) throw std::runtime_error("truncated face capture");
        for (std::size_t face = 0; face < 132; ++face)
            for (std::size_t c = 0; c < 3; ++c)
                mismatches += (mesh->faces[face].raw_color_components[c] >> (c == 1 ? 2 : 3)) !=
                    std::to_integer<unsigned>(captured[face * 52 + 40 + c]);
    }
    std::cout << "model=0 paint=8 frames=2 face_channels=792 mismatches=" << mismatches << '\n';
    return mismatches ? 1 : 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n'; return 2;
}

// Compare model-4 race-loader face colors with the captured Original object.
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
    if (argc != 3) throw std::runtime_error("usage: verifier dat305.bin captured-face-records.bin");
    const auto encoded = read(argv[1]);
    const auto captured = read(argv[2]);
    const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(encoded);
    const auto* payload = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (!payload || payload->face_count != 132 || captured.size() < 132 * 52)
        throw std::runtime_error("unexpected mesh or Original face count");
    auto prepared = mcr::render::prepare_vehicle_mesh(*payload);
    auto* mesh = std::get_if<mcr::render::VehicleMesh>(&prepared);
    if (!mesh || !mcr::render::replace_vehicle_face_color_with_texture_average(
                     *mesh, *payload, 0x9U, {200U, 200U, 200U}))
        throw std::runtime_error("face-color substitution failed");
    unsigned mismatches = 0;
    for (std::size_t face = 0; face < 132; ++face)
        for (std::size_t c = 0; c < 3; ++c)
            mismatches += (mesh->faces[face].raw_color_components[c] >> (c == 1 ? 2 : 3)) !=
                std::to_integer<unsigned>(captured[face * 52 + 40 + c]);
    std::cout << "model=4 faces=132 rgb565_channel_mismatches=" << mismatches << '\n';
    return mismatches == 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n'; return 2;
}

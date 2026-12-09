// Compare top-view screen origins of the prepared r94 Laser draws against the
// actual native world-to-screen helper, using original projectile/camera state.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
std::vector<std::byte> read_file(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() < 0) throw std::runtime_error("cannot open input");
    std::vector<std::byte> data(static_cast<std::size_t>(in.tellg()));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
        throw std::runtime_error("cannot read input");
    return data;
}
std::uint32_t word(const std::vector<std::byte>& bytes, std::size_t off) {
    if (off + 4U > bytes.size()) throw std::runtime_error("truncated input");
    std::uint32_t value{}; std::memcpy(&value, bytes.data() + off, 4U); return value;
}
}
int main(int argc, char** argv) {
    if (argc != 5) { std::cerr << "usage: verifier course.bin context.bin projectile.bin telemetry.bin\n"; return 2; }
    try {
        const auto course = read_file(argv[1]), contexts = read_file(argv[2]);
        const auto shots = read_file(argv[3]), telemetry = read_file(argv[4]);
        constexpr std::size_t context_size = 0x656U, shot_size = 472U, telemetry_size = 256U;
        if (contexts.size() % context_size || contexts.size() / context_size != 11U ||
            shots.size() % shot_size || telemetry.size() % telemetry_size)
            throw std::runtime_error("unexpected capture sizes");
        const auto parsed = mcr::formats::decode_asphalt_duell_course_payload(course);
        const auto* payload = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&parsed);
        if (!payload) throw std::runtime_error("invalid course payload");
        const std::array<float, 2U> offsets{{std::bit_cast<float>(payload->metadata_words[0]),
                                            std::bit_cast<float>(payload->metadata_words[1])}};
        const auto matrix = mcr::render::original_race_camera_matrix();
        unsigned tested = 0, mismatches = 0;
        for (std::size_t record = 0; record < 11U; ++record) {
            if (record == 2U) continue; // second split-screen view has a different camera
            const auto c = record * context_size;
            const auto tick = word(contexts, c);
            std::size_t shot = 0U, frame = 0U;
            while (shot < shots.size() && word(shots, shot) != tick) shot += shot_size;
            while (frame < telemetry.size() && word(telemetry, frame + 0xe4U) != tick) frame += telemetry_size;
            if (shot == shots.size() || frame == telemetry.size() || word(shots, shot + 8U) != 2U)
                throw std::runtime_error("missing two-shot state or camera sample");
            const auto camera_x = std::bit_cast<std::int32_t>(word(telemetry, frame + 0xdcU));
            const auto camera_y = std::bit_cast<std::int32_t>(word(telemetry, frame + 0xe0U));
            const auto expected_x = std::bit_cast<std::int32_t>(word(contexts, c + 16U + 0x0cU));
            const auto expected_y = std::bit_cast<std::int32_t>(word(contexts, c + 16U + 0x10U));
            bool match = false;
            for (std::size_t i = 0; i < 2U; ++i) {
                const auto p = shot + 88U + i * 48U;
                const auto projected = mcr::render::project_original_race_world_point(
                    {std::bit_cast<float>(word(shots, p)), std::bit_cast<float>(word(shots, p + 4U)),
                     std::bit_cast<float>(word(shots, p + 8U))}, matrix, offsets);
                match |= projected && (*projected)[0] - camera_x == expected_x &&
                                      (*projected)[1] - camera_y == expected_y;
            }
            ++tested; mismatches += !match;
            if (!match) std::cerr << "origin mismatch record=" << record << " tick=" << tick << '\n';
        }
        std::cout << "records=" << tested << " mismatches=" << mismatches << '\n';
        return mismatches ? 1 : 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}

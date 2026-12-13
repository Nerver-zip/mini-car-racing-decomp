// Inspect the course data consumed by the original computer controller.
//
// Usage: opponent_course_navigation_dump DAT_PATH COURSE_RESOURCE
//
// This reads only the supplied local DAT archive. It does not launch the game.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/opponent_course_navigation.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: opponent_course_navigation_dump DAT_PATH COURSE_RESOURCE\n";
        return 2;
    }

    std::size_t resource_id{};
    try {
        const std::string_view argument(argv[2]);
        std::size_t consumed{};
        const auto parsed = std::stoull(std::string(argument), &consumed, 0);
        if (consumed != argument.size() ||
            parsed >= mcr::formats::datfile_entry_count) {
            std::cerr << "invalid course resource ID\n";
            return 2;
        }
        resource_id = static_cast<std::size_t>(parsed);
    } catch (...) {
        std::cerr << "invalid course resource ID\n";
        return 2;
    }

    std::ifstream archive(argv[1], std::ios::binary);
    if (!archive) {
        std::cerr << "could not open DAT archive\n";
        return 1;
    }
    archive.seekg(0, std::ios::end);
    const auto end = archive.tellg();
    if (end < 0) {
        std::cerr << "could not size DAT archive\n";
        return 1;
    }
    const auto archive_size = static_cast<std::uint64_t>(end);
    archive.seekg(0, std::ios::beg);

    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    archive.read(reinterpret_cast<char*>(index_bytes.data()),
                 static_cast<std::streamsize>(index_bytes.size()));
    if (archive.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
        std::cerr << "could not read DAT index\n";
        return 1;
    }
    const auto parsed_index =
        mcr::formats::parse_datfile_index(index_bytes, archive_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed_index);
    const auto extent = index ? index->entry(resource_id) : std::nullopt;
    if (!extent || extent->length >
                       mcr::formats::asphalt_duell_course_max_payload_size) {
        std::cerr << "course resource extent is invalid\n";
        return 1;
    }

    std::vector<std::byte> payload(extent->length);
    archive.clear();
    archive.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    archive.read(reinterpret_cast<char*>(payload.data()),
                 static_cast<std::streamsize>(payload.size()));
    if (archive.gcount() != static_cast<std::streamsize>(payload.size())) {
        std::cerr << "could not read course resource\n";
        return 1;
    }
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(payload);
    const auto* course =
        std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course) {
        std::cerr << "course resource did not decode\n";
        return 1;
    }

    const auto navigation =
        mcr::simulation::build_opponent_course_navigation(*course);
    std::cout << std::setprecision(std::numeric_limits<float>::max_digits10)
              << "COURSE " << resource_id << " segments "
              << course->checkpoint_segment_count << " vectors "
              << navigation.navigation_vectors.size() << " objects "
              << navigation.controller_objects.size() << '\n';
    for (std::size_t i = 0U; i < navigation.navigation_vectors.size(); ++i) {
        const auto& vector = navigation.navigation_vectors[i];
        const auto& links = navigation.links[i];
        std::cout << "ROUTE " << i << " cp " << links.checkpoint
                  << " flag " << links.flag << " counts "
                  << static_cast<int>(links.forward_count) << ' '
                  << static_cast<int>(links.backward_count) << " links "
                  << links.forward[0] << ' ' << links.forward[1] << ' '
                  << links.backward[0] << ' ' << links.backward[1]
                  << " field34 " << links.field_34 << " nav "
                  << vector.target_x << ' ' << vector.target_y << ' '
                  << vector.direction_x << ' ' << vector.direction_y << ' '
                  << vector.length << '\n';
    }
    for (std::size_t i = 0U; i < navigation.controller_objects.size(); ++i) {
        const auto& object = navigation.controller_objects[i].record;
        std::cout << "OBJECT " << i << " type " << object.record_type
                  << " layer " << object.layer << " position "
                  << object.position.x << ' ' << object.position.y << ' '
                  << object.position.z << " direction " << object.direction.x
                  << ' ' << object.direction.y << ' ' << object.direction.z
                  << '\n';
    }
    return 0;
}

#include "mcr/formats/asphalt_duell_resource139.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <variant>
#include <vector>

namespace {

constexpr int skip_code = 77;
constexpr std::uint64_t expected_archive_size = 475'009'693;

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

bool matches(const mcr::formats::DatfileIndex& index, std::size_t id,
             std::uint32_t offset, std::uint32_t length) {
    const auto extent = index.entry(id);
    return extent && extent->offset == offset && extent->length == length;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return fail("expected the local datfile.dat path");
    }

    const std::filesystem::path path(argv[1]);
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error) {
        return fail("could not inspect the local archive path");
    }
    if (!exists) {
        std::cerr << "SKIP: local game data is missing: " << path << '\n';
        return skip_code;
    }
    if (!std::filesystem::is_regular_file(path, error) || error) {
        return fail("the local archive path is not a readable regular file");
    }

    const auto archive_size = std::filesystem::file_size(path, error);
    if (error || archive_size != expected_archive_size) {
        return fail("archive size does not match the documented Asphalt Duell build");
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return fail("could not open the local archive");
    }

    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    stream.read(reinterpret_cast<char*>(index_bytes.data()),
                static_cast<std::streamsize>(index_bytes.size()));
    if (stream.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
        return fail("could not read the complete index table");
    }

    const auto parsed = mcr::formats::parse_datfile_index(index_bytes, archive_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (index == nullptr) {
        return fail("the index parser rejected the local archive");
    }

    if (!matches(*index, 0, 3'400, 3'088'384) ||
        !matches(*index, 139, 295'859'737, 8'757) ||
        !matches(*index, 366, 474'371'357, 12'428) ||
        !matches(*index, 424, 475'006'483, 3'210)) {
        return fail("known archive extent landmarks did not match");
    }

    const auto resource_extent = index->entry(139);
    if (!resource_extent) {
        return fail("resource 139 is missing from the validated index");
    }
    std::vector<std::byte> resource_payload(resource_extent->length);
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(resource_extent->offset), std::ios::beg);
    if (!stream) {
        return fail("could not seek to resource 139");
    }
    stream.read(reinterpret_cast<char*>(resource_payload.data()),
                static_cast<std::streamsize>(resource_payload.size()));
    if (stream.gcount() != static_cast<std::streamsize>(resource_payload.size())) {
        return fail("could not read the bounded resource 139 payload");
    }

    const auto decoded_resource =
        mcr::formats::decode_asphalt_duell_resource139(resource_payload);
    const auto* resource =
        std::get_if<mcr::formats::Resource139View>(&decoded_resource);
    constexpr std::array<std::uint32_t, 6> expected_header{16, 32, 32, 0, 0, 10};
    if (resource == nullptr || resource->encoded_size != resource_payload.size() ||
        resource->header_words != expected_header) {
        return fail("resource 139 did not match its documented structure");
    }

    std::size_t total_records = 0;
    std::size_t zero_count_rows = 0;
    std::uint8_t minimum_count = 0xff;
    std::uint8_t maximum_count = 0;
    for (std::size_t group = 0;
         group < mcr::formats::resource139_group_count; ++group) {
        for (std::size_t row_index = 0;
             row_index < mcr::formats::resource139_rows_per_group; ++row_index) {
            const auto row = resource->row(group, row_index);
            if (!row) {
                return fail("resource 139 row access was outside its decoded bounds");
            }
            minimum_count = std::min(minimum_count, row->record_count);
            maximum_count = std::max(maximum_count, row->record_count);
            total_records += row->record_count;
            zero_count_rows += row->record_count == 0 ? 1U : 0U;
            for (std::size_t record_index = 0;
                 record_index < row->record_count; ++record_index) {
                if (!resource->record(group, row_index, record_index)) {
                    return fail("resource 139 record access was outside its decoded bounds");
                }
            }
        }
    }
    if (total_records != 2'719 || zero_count_rows != 167 ||
        minimum_count != 0 || maximum_count != 14) {
        return fail("resource 139 row-count totals did not match the local reference");
    }

    for (std::size_t id = 0; id + 1 < mcr::formats::datfile_entry_count; ++id) {
        const auto current = index->entry(id);
        const auto next = index->entry(id + 1);
        if (!current || !next ||
            static_cast<std::uint64_t>(current->offset) + current->length != next->offset) {
            return fail("archive extents are not the documented contiguous partition");
        }
    }

    const auto last = index->entry(mcr::formats::datfile_entry_count - 1);
    if (!last || static_cast<std::uint64_t>(last->offset) + last->length != archive_size) {
        return fail("the final extent does not end at the archive boundary");
    }

    std::cout << "validated 425 local archive extents and the bounded 8,757-byte "
                 "resource 139 structure\n";
    return 0;
}

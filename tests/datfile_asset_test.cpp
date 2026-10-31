#include "mcr/formats/datfile_index.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <variant>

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

    std::cout << "validated 425 local archive extents; only the 3,400-byte index was read\n";
    return 0;
}

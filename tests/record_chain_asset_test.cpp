#include "mcr/formats/asphalt_duell_record_chain.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <span>
#include <variant>
#include <vector>

namespace {

constexpr int skip_code = 77;
constexpr std::uint64_t expected_archive_size = 475'009'693;
constexpr std::array<std::size_t, 28> record_chain_ids{
    138,
    158, 159, 160, 161, 162, 163, 164, 165, 166, 167,
    168, 169, 170, 171, 172, 173, 174, 175, 176, 177,
    178, 180, 228, 229, 230, 231, 232,
};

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

    const auto parsed_index =
        mcr::formats::parse_datfile_index(index_bytes, archive_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed_index);
    if (index == nullptr) {
        return fail("the index parser rejected the local archive");
    }

    if (!matches(*index, 138, 295'852'819, 6'918) ||
        !matches(*index, 158, 301'200'156, 113'536) ||
        !matches(*index, 180, 302'934'786, 5'508) ||
        !matches(*index, 228, 305'318'392, 574) ||
        !matches(*index, 232, 305'328'010, 2'152)) {
        return fail("known record-chain resource extents did not match");
    }

    std::size_t total_records = 0;
    std::uint32_t minimum_count = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t maximum_count = 0;
    std::uint32_t minimum_step = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t maximum_step = 0;
    for (const auto id : record_chain_ids) {
        const auto extent = index->entry(id);
        if (!extent) {
            return fail("a documented record-chain resource is missing");
        }

        std::vector<std::byte> payload(extent->length);
        stream.clear();
        stream.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
        if (!stream) {
            return fail("could not seek to a bounded record-chain resource");
        }
        stream.read(reinterpret_cast<char*>(payload.data()),
                    static_cast<std::streamsize>(payload.size()));
        if (stream.gcount() != static_cast<std::streamsize>(payload.size())) {
            return fail("could not read a bounded record-chain resource");
        }

        const auto parsed =
            mcr::formats::decode_asphalt_duell_record_chain(payload);
        const auto* chain =
            std::get_if<mcr::formats::AsphaltDuellRecordChainView>(&parsed);
        if (chain == nullptr || chain->consumed_size != payload.size()) {
            return fail("a local resource did not match the bounded record-chain format");
        }

        minimum_count = std::min(minimum_count, chain->record_count);
        maximum_count = std::max(maximum_count, chain->record_count);
        total_records += chain->record_count;
        for (std::size_t i = 0; i < chain->record_count; ++i) {
            const auto record = chain->record(i);
            if (!record) {
                return fail("a record view exceeded its validated resource bounds");
            }
            minimum_step = std::min(minimum_step, record->step_bytes);
            maximum_step = std::max(maximum_step, record->step_bytes);
        }
    }

    if (total_records != 620 || minimum_count != 4 || maximum_count != 42 ||
        minimum_step != 36 || maximum_step != 5'832) {
        return fail("local record-chain totals did not match the documented sample set");
    }

    std::cout << "validated 28 local record-chain resources and 620 bounded records\n";
    return 0;
}

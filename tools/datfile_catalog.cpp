#include "mcr/formats/datfile_catalog.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

using mcr::formats::DatfileExtent;
using mcr::formats::DatfileIndexError;
using mcr::formats::DatfileIndexErrorCode;
using mcr::formats::DatfileSampleAnalysis;
using mcr::formats::DatfileSignature;
using mcr::formats::datfile_entry_count;
using mcr::formats::datfile_index_size;
using mcr::formats::datfile_signature_name;
using mcr::formats::parse_datfile_index;

constexpr std::size_t default_sample_limit = 256;
constexpr std::size_t maximum_sample_limit = 4096;
constexpr std::size_t prefix_length = 8;

struct EntrySample {
    DatfileExtent extent;
    std::size_t sample_bytes{};
    DatfileSampleAnalysis analysis;
    std::optional<std::array<std::uint8_t, prefix_length>> prefix;
};

struct Options {
    std::filesystem::path archive_path;
    std::size_t sample_limit{default_sample_limit};
};

[[nodiscard]] bool parse_size(std::string_view text, std::size_t& value) {
    if (text.empty()) {
        return false;
    }
    std::size_t parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() ||
        parsed == 0 || parsed > maximum_sample_limit) {
        return false;
    }
    value = parsed;
    return true;
}

void print_usage(std::ostream& out, const char* executable) {
    out << "Usage: " << executable
        << " ARCHIVE.dat [--sample-bytes N]\n"
        << "  N is between 1 and " << maximum_sample_limit
        << " bytes (default " << default_sample_limit << ").\n"
        << "  JSON metadata is written to stdout; sampled payload bytes are never emitted.\n";
}

[[nodiscard]] std::optional<Options> parse_options(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        print_usage(std::cout, argv[0]);
        return std::nullopt;
    }
    if (argc < 2 || std::string_view(argv[1]).starts_with("--")) {
        print_usage(std::cerr, argv[0]);
        return std::nullopt;
    }

    Options options{std::filesystem::path(argv[1]), default_sample_limit};
    for (int index = 2; index < argc; ++index) {
        if (std::string_view(argv[index]) != "--sample-bytes" ||
            index + 1 >= argc ||
            !parse_size(argv[index + 1], options.sample_limit)) {
            print_usage(std::cerr, argv[0]);
            return std::nullopt;
        }
        ++index;
    }
    return options;
}

[[nodiscard]] const char* index_error_name(DatfileIndexErrorCode code) noexcept {
    switch (code) {
    case DatfileIndexErrorCode::index_too_small: return "index_too_small";
    case DatfileIndexErrorCode::archive_too_small: return "archive_too_small";
    case DatfileIndexErrorCode::extent_before_payload: return "extent_before_payload";
    case DatfileIndexErrorCode::extent_out_of_bounds: return "extent_out_of_bounds";
    }
    return "unknown_index_error";
}

[[nodiscard]] bool read_sample(std::ifstream& stream, std::uint64_t archive_size,
                               const DatfileExtent& extent, std::size_t sample_limit,
                               EntrySample& entry, std::size_t resource_id) {
    const auto sample_size = std::min<std::size_t>(
        sample_limit, static_cast<std::size_t>(extent.length));
    entry.extent = extent;
    entry.sample_bytes = sample_size;

    std::vector<std::byte> sample(sample_size);
    if (sample.empty()) {
        entry.analysis = mcr::formats::analyze_datfile_sample(sample);
        return true;
    }

    if (static_cast<std::uint64_t>(extent.offset) > archive_size ||
        static_cast<std::uint64_t>(extent.offset) >
            static_cast<std::uint64_t>(std::numeric_limits<std::streamoff>::max())) {
        std::cerr << "error: resource " << resource_id
                  << " has an unreadable file offset\n";
        return false;
    }

    stream.clear();
    stream.seekg(static_cast<std::streamoff>(extent.offset), std::ios::beg);
    if (!stream) {
        std::cerr << "error: could not seek to resource " << resource_id << '\n';
        return false;
    }
    stream.read(reinterpret_cast<char*>(sample.data()),
                static_cast<std::streamsize>(sample.size()));
    if (stream.gcount() != static_cast<std::streamsize>(sample.size())) {
        std::cerr << "error: short read while sampling resource " << resource_id << '\n';
        return false;
    }

    entry.analysis = mcr::formats::analyze_datfile_sample(sample);
    if (sample.size() >= prefix_length) {
        std::array<std::uint8_t, prefix_length> prefix{};
        for (std::size_t index = 0; index < prefix.size(); ++index) {
            prefix[index] = std::to_integer<std::uint8_t>(sample[index]);
        }
        entry.prefix = prefix;
    }
    return true;
}

[[nodiscard]] bool load_entries(std::ifstream& stream, std::uint64_t archive_size,
                                const mcr::formats::DatfileIndex& index,
                                std::size_t sample_limit,
                                std::array<EntrySample, datfile_entry_count>& entries) {
    for (std::size_t id = 0; id < entries.size(); ++id) {
        const auto extent = index.entry(id);
        if (!extent || !read_sample(stream, archive_size, *extent, sample_limit,
                                     entries[id], id)) {
            return false;
        }
    }
    return true;
}

void write_json(std::uint64_t archive_size, std::size_t sample_limit,
                const std::array<EntrySample, datfile_entry_count>& entries) {
    constexpr std::array signatures{
        DatfileSignature::unknown,
        DatfileSignature::riff_wave,
        DatfileSignature::riff,
        DatfileSignature::png,
        DatfileSignature::jpeg,
        DatfileSignature::gif,
        DatfileSignature::bmp,
        DatfileSignature::dds,
        DatfileSignature::zip,
        DatfileSignature::ogg,
        DatfileSignature::mp3_id3,
        DatfileSignature::mz,
    };
    constexpr std::array<std::string_view, 7> bucket_names{
        "lt_1KiB", "1KiB_to_lt_4KiB", "4KiB_to_lt_16KiB",
        "16KiB_to_lt_64KiB", "64KiB_to_lt_256KiB",
        "256KiB_to_lt_1MiB", "ge_1MiB",
    };
    std::array<std::size_t, signatures.size()> signature_counts{};
    std::array<std::size_t, bucket_names.size()> bucket_counts{};
    std::map<std::array<std::uint8_t, prefix_length>, std::vector<std::size_t>>
        prefix_groups;

    for (std::size_t id = 0; id < entries.size(); ++id) {
        const auto signature_index = static_cast<std::size_t>(entries[id].analysis.signature);
        if (signature_index < signature_counts.size()) {
            ++signature_counts[signature_index];
        }

        const auto length = entries[id].extent.length;
        const std::size_t bucket =
            length < 1024U ? 0 :
            length < 4096U ? 1 :
            length < 16384U ? 2 :
            length < 65536U ? 3 :
            length < 262144U ? 4 :
            length < 1048576U ? 5 : 6;
        ++bucket_counts[bucket];

        if (entries[id].prefix) {
            prefix_groups[*entries[id].prefix].push_back(id);
        }
    }

    std::vector<const std::vector<std::size_t>*> repeated_prefixes;
    for (const auto& [prefix, ids] : prefix_groups) {
        static_cast<void>(prefix);
        if (ids.size() > 1) {
            repeated_prefixes.push_back(&ids);
        }
    }
    std::sort(repeated_prefixes.begin(), repeated_prefixes.end(),
              [](const auto* left, const auto* right) {
                  return left->front() < right->front();
              });

    std::cout.imbue(std::locale::classic());
    std::cout << std::fixed << std::setprecision(6);
    std::cout << "{\n"
              << "  \"schema\": \"mcr.datfile-catalog.v1\",\n"
              << "  \"archive_size\": " << archive_size << ",\n"
              << "  \"sample_limit_bytes\": " << sample_limit << ",\n"
              << "  \"entry_count\": " << entries.size() << ",\n"
              << "  \"entries\": [\n";
    for (std::size_t id = 0; id < entries.size(); ++id) {
        const auto& entry = entries[id];
        std::cout << "    {\"id\": " << id
                  << ", \"offset\": " << entry.extent.offset
                  << ", \"length\": " << entry.extent.length
                  << ", \"signature\": \""
                  << datfile_signature_name(entry.analysis.signature)
                  << "\", \"sample_bytes\": " << entry.sample_bytes
                  << ", \"sample_entropy_bits_per_byte\": "
                  << entry.analysis.shannon_entropy_bits_per_byte << "}";
        std::cout << (id + 1 == entries.size() ? "\n" : ",\n");
    }
    std::cout << "  ],\n  \"summary\": {\n"
              << "    \"signature_counts\": [\n";
    bool first = true;
    for (std::size_t i = 0; i < signatures.size(); ++i) {
        if (!first) {
            std::cout << ",\n";
        }
        first = false;
        std::cout << "      {\"signature\": \""
                  << datfile_signature_name(signatures[i])
                  << "\", \"count\": " << signature_counts[i] << "}";
    }
    std::cout << "\n    ],\n    \"length_buckets\": [\n";
    for (std::size_t i = 0; i < bucket_names.size(); ++i) {
        std::cout << "      {\"bucket\": \"" << bucket_names[i]
                  << "\", \"count\": " << bucket_counts[i] << "}";
        std::cout << (i + 1 == bucket_names.size() ? "\n" : ",\n");
    }

    std::cout << "    ],\n    \"id_windows\": [\n";
    for (std::size_t first_id = 0; first_id < entries.size(); first_id += 64) {
        const auto end_id = std::min(first_id + 64, entries.size());
        std::uint32_t minimum_length = std::numeric_limits<std::uint32_t>::max();
        std::uint32_t maximum_length = 0;
        std::uint64_t total_length = 0;
        double total_entropy = 0.0;
        for (std::size_t id = first_id; id < end_id; ++id) {
            const auto length = entries[id].extent.length;
            minimum_length = std::min(minimum_length, length);
            maximum_length = std::max(maximum_length, length);
            total_length += length;
            total_entropy += entries[id].analysis.shannon_entropy_bits_per_byte;
        }
        const auto count = end_id - first_id;
        std::cout << "      {\"first_id\": " << first_id
                  << ", \"last_id\": " << (end_id - 1)
                  << ", \"length_min\": " << minimum_length
                  << ", \"length_max\": " << maximum_length
                  << ", \"length_mean\": "
                  << static_cast<double>(total_length) / static_cast<double>(count)
                  << ", \"sample_entropy_mean_bits_per_byte\": "
                  << total_entropy / static_cast<double>(count) << "}";
        std::cout << (end_id == entries.size() ? "\n" : ",\n");
    }

    std::cout << "    ],\n    \"repeated_sample_prefixes\": [\n";
    for (std::size_t group_index = 0;
         group_index < repeated_prefixes.size(); ++group_index) {
        const auto& ids = *repeated_prefixes[group_index];
        std::cout << "      {\"prefix_length_bytes\": " << prefix_length
                  << ", \"entry_count\": " << ids.size() << ", \"ids\": [";
        for (std::size_t index = 0; index < ids.size(); ++index) {
            if (index != 0) {
                std::cout << ", ";
            }
            std::cout << ids[index];
        }
        std::cout << "]}";
        std::cout << (group_index + 1 == repeated_prefixes.size() ? "\n" : ",\n");
    }
    std::cout << "    ]\n  }\n}\n";
}

[[nodiscard]] int run(const Options& options) {
    std::error_code size_error;
    const auto file_size = std::filesystem::file_size(options.archive_path, size_error);
    if (size_error) {
        std::cerr << "error: could not read archive file size\n";
        return 1;
    }
    if (file_size > std::numeric_limits<std::uint64_t>::max()) {
        std::cerr << "error: archive is too large for the index parser\n";
        return 1;
    }
    const auto archive_size = static_cast<std::uint64_t>(file_size);

    std::ifstream stream(options.archive_path, std::ios::binary);
    if (!stream) {
        std::cerr << "error: could not open archive\n";
        return 1;
    }

    std::array<std::byte, datfile_index_size> index_bytes{};
    stream.read(reinterpret_cast<char*>(index_bytes.data()),
                static_cast<std::streamsize>(index_bytes.size()));
    if (stream.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
        std::cerr << "error: archive does not contain a complete index table\n";
        return 1;
    }

    const auto parsed = parse_datfile_index(index_bytes, archive_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (index == nullptr) {
        const auto& error = std::get<DatfileIndexError>(parsed);
        std::cerr << "error: invalid archive index: " << index_error_name(error.code);
        if (error.entry_index < datfile_entry_count) {
            std::cerr << " at resource " << error.entry_index;
        }
        std::cerr << '\n';
        return 1;
    }

    std::array<EntrySample, datfile_entry_count> entries{};
    if (!load_entries(stream, archive_size, *index, options.sample_limit, entries)) {
        return 1;
    }
    write_json(archive_size, options.sample_limit, entries);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const auto options = parse_options(argc, argv);
    if (!options) {
        return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 2;
    }
    return run(*options);
}

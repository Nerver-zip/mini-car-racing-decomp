#include "dat.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <variant>

namespace mcr::app::race {

namespace {

[[nodiscard]] formats::DatfileIndex read_dat_index(const std::filesystem::path &path,
                                                   std::ifstream &file) {
    const auto size = std::filesystem::file_size(path);
    if (size < formats::datfile_index_size)
        throw std::runtime_error("DAT file is smaller than its index table: " + path.string());
    file.open(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    std::array<std::byte, formats::datfile_index_size> bytes{};
    file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(bytes.size()))
        throw std::runtime_error("could not read DAT index table");
    const auto parsed = formats::parse_datfile_index(bytes, size);
    const auto *index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    return *index;
}

} // namespace

DatFile::DatFile(const std::filesystem::path &path) : index(read_dat_index(path, file)) {}

std::vector<std::byte> DatFile::read(std::size_t resource_id, std::size_t maximum_size,
                                     const char *type) {
    const auto extent = index.entry(resource_id);
    if (!extent) throw std::runtime_error(std::string(type) + " resource is outside DAT index");
    if (extent->length > maximum_size)
        throw std::runtime_error(std::string(type) + " resource exceeds the bounded decoder limit");
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(bytes.size()))
        throw std::runtime_error(std::string("could not read indexed ") + type + " resource");
    return bytes;
}

} // namespace mcr::app::race

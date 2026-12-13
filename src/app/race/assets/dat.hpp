#pragma once

#include "mcr/formats/datfile_index.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <vector>

namespace mcr::app::race {

// Keep the validated index paired with the open DAT. Decoders receive
// owned bytes and must keep them alive for the lifetime of any views.
class DatFile {
  public:
    explicit DatFile(const std::filesystem::path &path);
    [[nodiscard]] std::vector<std::byte> read(std::size_t resource_id, std::size_t maximum_size,
                                              const char *type);

  private:
    std::ifstream file;
    formats::DatfileIndex index;
};

} // namespace mcr::app::race

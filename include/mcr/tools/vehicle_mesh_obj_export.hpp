#pragma once

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>

namespace mcr::tools {

enum class VehicleMeshObjExportErrorCode {
    destination_exists,
    permission_denied,
    invalid_mesh,
    io_error,
};

struct VehicleMeshObjExportError {
    VehicleMeshObjExportErrorCode code{};
    std::string message;
};

// Creates a new OBJ exclusively. An existing destination is never replaced.
// Returns no error on success.
[[nodiscard]] std::optional<VehicleMeshObjExportError>
export_vehicle_mesh_obj(const std::filesystem::path& path,
                        std::size_t resource_id,
                        const formats::AsphaltDuellMeshPayloadView& mesh);

} // namespace mcr::tools

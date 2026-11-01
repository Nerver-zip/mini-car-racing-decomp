#include "mcr/tools/vehicle_mesh_obj_export.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace mcr::tools {
namespace {

class ExclusiveFile {
public:
    ExclusiveFile() = default;
    ExclusiveFile(const ExclusiveFile&) = delete;
    ExclusiveFile& operator=(const ExclusiveFile&) = delete;

    ~ExclusiveFile() { close_ignoring_error(); }

    bool create(const std::filesystem::path& path, std::error_code& error) noexcept {
#ifdef _WIN32
        handle_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) {
            error = std::error_code(static_cast<int>(GetLastError()),
                                    std::system_category());
            return false;
        }
#else
        int flags = O_WRONLY | O_CREAT | O_EXCL;
#ifdef O_CLOEXEC
        flags |= O_CLOEXEC;
#endif
        descriptor_ = ::open(path.c_str(), flags, 0666);
        if (descriptor_ < 0) {
            error = std::error_code(errno, std::generic_category());
            return false;
        }
#endif
        return true;
    }

    bool write_all(std::string_view contents, std::error_code& error) noexcept {
        std::size_t written_total = 0;
        while (written_total < contents.size()) {
#ifdef _WIN32
            const auto remaining = contents.size() - written_total;
            const auto chunk = static_cast<DWORD>(std::min<std::size_t>(
                remaining, static_cast<std::size_t>(std::numeric_limits<DWORD>::max())));
            DWORD written = 0;
            if (!WriteFile(handle_, contents.data() + written_total, chunk, &written,
                           nullptr)) {
                error = std::error_code(static_cast<int>(GetLastError()),
                                        std::system_category());
                return false;
            }
            if (written == 0) {
                error = std::make_error_code(std::errc::io_error);
                return false;
            }
            written_total += written;
#else
            const auto remaining = contents.size() - written_total;
            const auto chunk = std::min<std::size_t>(
                remaining, static_cast<std::size_t>(std::numeric_limits<ssize_t>::max()));
            const auto written = ::write(descriptor_, contents.data() + written_total,
                                         chunk);
            if (written < 0) {
                if (errno == EINTR) {
                    continue;
                }
                error = std::error_code(errno, std::generic_category());
                return false;
            }
            if (written == 0) {
                error = std::make_error_code(std::errc::io_error);
                return false;
            }
            written_total += static_cast<std::size_t>(written);
#endif
        }
        return true;
    }

    bool close(std::error_code& error) noexcept {
#ifdef _WIN32
        if (handle_ == INVALID_HANDLE_VALUE) {
            return true;
        }
        const auto handle = handle_;
        handle_ = INVALID_HANDLE_VALUE;
        if (!CloseHandle(handle)) {
            error = std::error_code(static_cast<int>(GetLastError()),
                                    std::system_category());
            return false;
        }
#else
        if (descriptor_ < 0) {
            return true;
        }
        const int descriptor = descriptor_;
        descriptor_ = -1;
        if (::close(descriptor) != 0) {
            error = std::error_code(errno, std::generic_category());
            return false;
        }
#endif
        return true;
    }

private:
    void close_ignoring_error() noexcept {
        std::error_code ignored;
        (void)close(ignored);
    }

#ifdef _WIN32
    HANDLE handle_{INVALID_HANDLE_VALUE};
#else
    int descriptor_{-1};
#endif
};

VehicleMeshObjExportError path_error(const std::filesystem::path& path,
                                     VehicleMeshObjExportErrorCode code,
                                     std::string_view action,
                                     const std::error_code& error) {
    return {code, std::string(action) + " '" + path.string() + "': " +
                      error.message()};
}

bool is_existing_destination_error(const std::error_code& error) noexcept {
#ifdef _WIN32
    return error.value() == ERROR_FILE_EXISTS ||
           error.value() == ERROR_ALREADY_EXISTS;
#else
    return error.value() == EEXIST;
#endif
}

bool is_permission_error(const std::error_code& error) noexcept {
#ifdef _WIN32
    return error.value() == ERROR_ACCESS_DENIED;
#else
    return error.value() == EACCES || error.value() == EPERM;
#endif
}

} // namespace

std::optional<VehicleMeshObjExportError> export_vehicle_mesh_obj(
    const std::filesystem::path& path, std::size_t resource_id,
    const formats::AsphaltDuellMeshPayloadView& mesh) {
    std::ostringstream serialized;
    serialized << "# Local geometry view for DAT resource " << resource_id << ".\n"
               << "# Coordinates are emitted as stored signed-int32 values; axes, UVs, "
                  "normals and materials are unresolved.\n"
               << "o asphalt_duell_resource_" << resource_id << '\n';
    for (std::size_t i = 0; i < mesh.vertex_count; ++i) {
        const auto point = mesh.vertex(i);
        if (!point) {
            return VehicleMeshObjExportError{
                VehicleMeshObjExportErrorCode::invalid_mesh,
                "error: mesh vertex view is outside the validated payload"};
        }
        serialized << "v " << point->x << ' ' << point->y << ' ' << point->z << '\n';
    }
    for (std::size_t i = 0; i < mesh.face_count; ++i) {
        const auto face = mesh.face(i);
        if (!face || (face->corner_count != 3 && face->corner_count != 4)) {
            return VehicleMeshObjExportError{
                VehicleMeshObjExportErrorCode::invalid_mesh,
                "error: face view has an invalid corner count or extent"};
        }
        serialized << 'f';
        for (std::size_t corner = 0; corner < face->corner_count; ++corner) {
            const auto vertex_index = face->vertex_indices[corner];
            if (vertex_index < 0 ||
                static_cast<std::uint32_t>(vertex_index) >= mesh.vertex_count) {
                return VehicleMeshObjExportError{
                    VehicleMeshObjExportErrorCode::invalid_mesh,
                    "error: face references a vertex outside the mesh"};
            }
            serialized << ' ' << (static_cast<std::size_t>(vertex_index) + 1U);
        }
        serialized << '\n';
    }
    if (!serialized) {
        return VehicleMeshObjExportError{
            VehicleMeshObjExportErrorCode::io_error,
            "error: could not serialize OBJ contents in memory"};
    }
    const auto contents = serialized.str();

    ExclusiveFile output;
    std::error_code error;
    if (!output.create(path, error)) {
        if (is_existing_destination_error(error)) {
            return VehicleMeshObjExportError{
                VehicleMeshObjExportErrorCode::destination_exists,
                "error: OBJ destination already exists: '" + path.string() + "'"};
        }
        if (is_permission_error(error)) {
            return path_error(path, VehicleMeshObjExportErrorCode::permission_denied,
                              "error: permission denied creating OBJ destination",
                              error);
        }
        return path_error(path, VehicleMeshObjExportErrorCode::io_error,
                          "error: could not create OBJ destination", error);
    }
    if (!output.write_all(contents, error)) {
        return path_error(path, VehicleMeshObjExportErrorCode::io_error,
                          "error: could not write OBJ destination", error);
    }
    if (!output.close(error)) {
        return path_error(path, VehicleMeshObjExportErrorCode::io_error,
                          "error: could not close OBJ destination", error);
    }
    return std::nullopt;
}

} // namespace mcr::tools

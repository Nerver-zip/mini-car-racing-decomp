#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/tools/vehicle_mesh_obj_export.hpp"

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace {

using mcr::formats::AsphaltDuellMeshPayloadParseResult;
using mcr::formats::AsphaltDuellMeshPayloadView;
using mcr::formats::decode_asphalt_duell_mesh_payload;
using mcr::tools::VehicleMeshObjExportErrorCode;
using mcr::tools::VehicleMeshObjExportError;
using mcr::tools::export_vehicle_mesh_obj;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void append_u16(std::vector<std::byte>& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::byte>(value & 0xffU));
    bytes.push_back(static_cast<std::byte>((value >> 8U) & 0xffU));
}

void append_u32(std::vector<std::byte>& bytes, std::uint32_t value) {
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        bytes.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xffU));
    }
}

std::vector<std::byte> make_triangle_payload() {
    std::vector<std::byte> payload(40, std::byte{0});
    payload[0] = std::byte{1}; // mode 1
    payload[36] = std::byte{3}; // three vertices
    append_u32(payload, static_cast<std::uint32_t>(-1));
    append_u32(payload, 2);
    append_u32(payload, 3);
    append_u32(payload, 4);
    append_u32(payload, 5);
    append_u32(payload, 6);
    append_u32(payload, 7);
    append_u32(payload, 8);
    append_u32(payload, 9);
    append_u32(payload, 1); // face count
    append_u16(payload, 0);
    append_u16(payload, 1);
    append_u16(payload, 2);
    append_u16(payload, 0);
    for (int i = 0; i < 24; ++i) {
        payload.push_back(std::byte{0});
    }
    payload[40U + 36U + 4U + 27U] = std::byte{3}; // triangle corner count
    payload[40U + 36U + 4U + 28U] = std::byte{0xff}; // no texture sentinel
    append_u32(payload, 0); // palette count
    append_u32(payload, 0); // texture count
    return payload;
}

class TemporaryDirectory {
public:
    TemporaryDirectory() {
        const auto base = std::filesystem::temp_directory_path();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (unsigned int attempt = 0; attempt < 100; ++attempt) {
            path_ = base / ("mcr-obj-export-" + std::to_string(stamp) + "-" +
                            std::to_string(attempt));
            std::error_code error;
            if (std::filesystem::create_directory(path_, error)) {
                return;
            }
            if (error && error != std::errc::file_exists) {
                throw std::filesystem::filesystem_error(
                    "create temporary OBJ test directory", path_, error);
            }
        }
        throw std::runtime_error("could not reserve a temporary OBJ test directory");
    }

    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "could not open exported OBJ for reading");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void write_file(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary);
    require(static_cast<bool>(output), "could not create fixture file");
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    require(static_cast<bool>(output), "could not write fixture file");
}

std::string expected_obj() {
    return "# Local geometry view for DAT resource 266.\n"
           "# Coordinates are emitted as stored signed-int32 values; axes, UVs, "
           "normals and materials are unresolved.\n"
           "o asphalt_duell_resource_266\n"
           "v -1 2 3\n"
           "v 4 5 6\n"
           "v 7 8 9\n"
           "f 1 2 3\n";
}

void test_successful_export(const std::filesystem::path& directory,
                            const AsphaltDuellMeshPayloadView& mesh) {
    const auto destination = directory / "new.obj";
    const auto result = export_vehicle_mesh_obj(destination, 266, mesh);
    require(!result, "export to a new destination should succeed");
    require(read_file(destination) == expected_obj(),
            "new OBJ output differs from the established serialization format");
}

void test_existing_destination_is_preserved(
    const std::filesystem::path& directory,
    const AsphaltDuellMeshPayloadView& mesh) {
    const auto destination = directory / "existing.obj";
    const std::string original = "keep this file unchanged\n";
    write_file(destination, original);
    const auto result = export_vehicle_mesh_obj(destination, 266, mesh);
    require(result.has_value(), "existing destination should be rejected");
    require(result->code == VehicleMeshObjExportErrorCode::destination_exists,
            "existing destination should have a specific error code");
    require(result->message.find("already exists") != std::string::npos,
            "existing destination error should be actionable");
    require(read_file(destination) == original,
            "existing destination contents were modified");
}

void test_invalid_destination(const std::filesystem::path& directory,
                              const AsphaltDuellMeshPayloadView& mesh) {
    const auto destination = directory / "missing-parent" / "invalid.obj";
    const auto result = export_vehicle_mesh_obj(destination, 266, mesh);
    require(result.has_value(), "destination with a missing parent should fail");
    require(result->code == VehicleMeshObjExportErrorCode::io_error,
            "invalid destination should be reported as an I/O error");
    require(result->message.find(destination.string()) != std::string::npos,
            "invalid destination error should identify the path");
}

void test_concurrent_creation_is_exclusive(
    const std::filesystem::path& directory,
    const AsphaltDuellMeshPayloadView& mesh) {
    const auto destination = directory / "racing-writers.obj";
    std::mutex mutex;
    std::condition_variable condition;
    unsigned int ready = 0;
    bool start = false;
    std::array<std::optional<VehicleMeshObjExportError>, 2> results;
    const auto writer = [&](std::size_t index) {
        {
            std::unique_lock lock(mutex);
            ++ready;
            condition.notify_all();
            condition.wait(lock, [&] { return start; });
        }
        results[index] = export_vehicle_mesh_obj(destination, 266, mesh);
    };
    std::thread first(writer, 0);
    std::thread second(writer, 1);
    {
        std::unique_lock lock(mutex);
        condition.wait(lock, [&] { return ready == 2; });
        start = true;
    }
    condition.notify_all();
    first.join();
    second.join();

    const unsigned int failures = static_cast<unsigned int>(results[0].has_value()) +
                                  static_cast<unsigned int>(results[1].has_value());
    require(failures == 1, "exactly one concurrent export must create the path");
    const auto& rejected = results[0] ? results[0] : results[1];
    require(rejected->code == VehicleMeshObjExportErrorCode::destination_exists,
            "losing concurrent export should report the destination collision");
    require(read_file(destination) == expected_obj(),
            "concurrent export should leave one complete OBJ file");
}

#ifndef _WIN32
void test_permission_denied(const std::filesystem::path& directory,
                           const AsphaltDuellMeshPayloadView& mesh) {
    if (::geteuid() == 0) {
        return; // Root bypasses directory write bits, so this check would be meaningless.
    }
    const auto restricted = directory / "restricted";
    std::filesystem::create_directory(restricted);
    std::filesystem::permissions(
        restricted,
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace);
    const auto result = export_vehicle_mesh_obj(restricted / "denied.obj", 266, mesh);
    std::filesystem::permissions(restricted, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    require(result.has_value(), "unwritable destination should fail");
    require(result->code == VehicleMeshObjExportErrorCode::permission_denied,
            "permission failure should have a specific error code");
    require(result->message.find("permission denied") != std::string::npos,
            "permission failure should be actionable");
}
#endif

} // namespace

int main() {
    try {
        const auto payload = make_triangle_payload();
        const auto parse_result = decode_asphalt_duell_mesh_payload(payload);
        const auto* mesh = std::get_if<AsphaltDuellMeshPayloadView>(&parse_result);
        require(mesh != nullptr, "test mesh fixture did not parse");

        TemporaryDirectory directory;
        test_successful_export(directory.path(), *mesh);
        test_existing_destination_is_preserved(directory.path(), *mesh);
        test_invalid_destination(directory.path(), *mesh);
        test_concurrent_creation_is_exclusive(directory.path(), *mesh);
#ifndef _WIN32
        test_permission_denied(directory.path(), *mesh);
#endif
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}

#include "mcr/app/native_vehicle_preview.hpp"

#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <array>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <variant>

namespace mcr::app {

struct NativeVehiclePreview::Impl {
    std::ifstream dat;
    formats::DatfileIndex index;
    render::NativeRenderer renderer;
    render::OrbitCamera camera;
    std::optional<std::size_t> loaded_model;
    std::int32_t loaded_paint{};
    // The loaded payload and unposed wheels, projected anew for each angle.
    std::vector<std::byte> payload_bytes;
    std::optional<render::VehicleMesh> loaded_mesh;
    std::optional<render::PinnedWheelTexture> wheel_texture;

    Impl(const std::filesystem::path& path, const std::filesystem::path& exe)
        : dat(path, std::ios::binary),
          renderer(render::NativeRendererConfig{
              .title = "Asphalt Duell vehicle preview",
              .width = width, .height = height, .hidden = true}) {
        if (!dat) throw std::runtime_error("could not open DAT for vehicle preview");
        const auto size = std::filesystem::file_size(path);
        std::array<std::byte, formats::datfile_index_size> raw{};
        dat.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
        if (!dat) throw std::runtime_error("could not read DAT index for vehicle preview");
        const auto parsed = formats::parse_datfile_index(raw, size);
        const auto* parsed_index = std::get_if<formats::DatfileIndex>(&parsed);
        if (parsed_index == nullptr) throw std::runtime_error("invalid DAT index for vehicle preview");
        index = *parsed_index;
        if (std::filesystem::is_regular_file(exe)) {
            const auto loaded = render::load_pinned_wheel_texture(exe);
            if (const auto* wheel = std::get_if<render::PinnedWheelTexture>(&loaded)) {
                wheel_texture = *wheel;
            }
        }
        camera.set_native_picker_view(true);
        const std::vector<std::uint16_t> black(static_cast<std::size_t>(width) * height, 0U);
        renderer.replace_background_rgb565(width, height, black);
    }

    void load(std::size_t model, std::int32_t paint) {
        // The picker reads the player's emblem as paint (VA 0x401d59).
        const auto id =
            formats::asphalt_duell_vehicle_model_resource_id(model, paint);
        if (!id) throw std::runtime_error("vehicle preview model is out of range");
        const auto extent = index.entry(*id);
        if (!extent || extent->length > formats::asphalt_duell_mesh_max_payload_size) {
            throw std::runtime_error("invalid vehicle preview resource extent");
        }
        loaded_model.reset();
        auto& bytes = payload_bytes;
        bytes.assign(extent->length, std::byte{});
        dat.clear();
        dat.seekg(extent->offset);
        dat.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!dat) throw std::runtime_error("could not read vehicle preview resource");
        const auto decoded = formats::decode_asphalt_duell_mesh_payload(bytes);
        const auto* view = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
        if (view == nullptr) throw std::runtime_error("invalid vehicle preview payload");
        auto mesh_result = render::prepare_vehicle_mesh(*view);
        auto material_result = render::prepare_material_diagnostic(*view);
        auto* mesh = std::get_if<render::VehicleMesh>(&mesh_result);
        auto* material = std::get_if<render::DiagnosticMaterial>(&material_result);
        if (mesh == nullptr || material == nullptr) {
            throw std::runtime_error("could not prepare vehicle preview mesh/material");
        }
        if (wheel_texture && !render::append_pinned_wheel_texture(*material, *wheel_texture)) {
            throw std::runtime_error("could not attach vehicle preview wheel texture");
        }
        renderer.replace_scene(*mesh, *material);
        loaded_mesh = *mesh;
        camera.fit(mesh->display_minimum, mesh->display_maximum);
        loaded_model = model;
        loaded_paint = paint;
    }
};

NativeVehiclePreview::NativeVehiclePreview(const std::filesystem::path& path,
                                           const std::filesystem::path& executable)
    : impl_(std::make_unique<Impl>(path, executable)) {}
NativeVehiclePreview::~NativeVehiclePreview() = default;

std::vector<std::uint8_t> NativeVehiclePreview::frame(std::size_t model,
                                                      std::int32_t paint,
                                                      double degrees) {
    if (!impl_->loaded_model || *impl_->loaded_model != model ||
        impl_->loaded_paint != paint)
        impl_->load(model, paint);
    impl_->camera.set_native_picker_angle_degrees(degrees);
    render::NativeFrameOptions options;
    options.width = width;
    options.height = height;
    options.show_texture_atlas = false;
    options.native_scanline_preview = true;
    options.backface_culling = true;
    const auto decoded =
        formats::decode_asphalt_duell_mesh_payload(impl_->payload_bytes);
    const auto* view = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (view == nullptr || !impl_->loaded_mesh || !impl_->loaded_mesh->native_wheels) {
        throw std::runtime_error("vehicle preview has no wheel assembly");
    }
    const auto transformed_degrees =
        impl_->camera.native_picker_transform_angle_degrees();
    // The picker's per-row Z reference table (0x401cf8..0x401d1e) is zero
    // except -89 for the last row.
    auto projected = render::project_native_picker_vehicle(
        *view, *impl_->loaded_mesh->native_wheels,
        render::native_picker_projection_matrix(transformed_degrees),
        render::native_picker_orientation_matrix(transformed_degrees),
        model == 7U ? -89 : 0);
    auto* projection = std::get_if<render::NativePickerProjection>(&projected);
    if (projection == nullptr) {
        throw std::runtime_error("could not project vehicle preview");
    }
    options.picker_vehicle_projection = std::move(*projection);
    impl_->renderer.draw(impl_->camera, options);
    int actual_width = 0, actual_height = 0;
    auto pixels = impl_->renderer.read_picture_rgba(actual_width, actual_height);
    if (actual_width != width || actual_height != height) {
        throw std::runtime_error("unexpected vehicle preview dimensions");
    }
    return pixels;
}

}  // namespace mcr::app

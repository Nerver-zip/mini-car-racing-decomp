#include "vehicle.hpp"
#include "course.hpp"
#include "race/scene/projection.hpp"

#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::app::race {

[[nodiscard]] std::optional<render::PinnedWheelTexture> load_wheel_texture(const Options &options) {
    if (!std::filesystem::is_regular_file(options.executable_path)) {
        if (options.executable_explicit)
            throw std::runtime_error("pinned executable is missing: " +
                                     options.executable_path.string());
        std::cerr << "wheel_texture=unavailable executable_missing diagnostic_fallback\n";
        return std::nullopt;
    }
    const auto decoded = render::load_pinned_wheel_texture(options.executable_path);
    const auto *texture = std::get_if<render::PinnedWheelTexture>(&decoded);
    if (texture == nullptr) {
        const auto &error = std::get<render::PinnedWheelTextureError>(decoded);
        if (error.code == render::PinnedWheelTextureErrorCode::digest_mismatch)
            throw std::runtime_error("wheel texture executable SHA-256 is not the pinned build");
        throw std::runtime_error("could not decode pinned executable wheel texture");
    }
    return *texture;
}

[[nodiscard]] render::PinnedSmokeNoiseTable load_smoke_noise_table(const Options &options) {
    if (!std::filesystem::is_regular_file(options.executable_path)) {
        if (options.executable_explicit)
            throw std::runtime_error("pinned executable is missing: " +
                                     options.executable_path.string());
        std::cerr << "smoke_noise_table=unavailable executable_missing uniform_fallback\n";
        return render::fallback_smoke_noise_table();
    }
    const auto loaded = render::load_pinned_smoke_noise_table(options.executable_path);
    const auto *table = std::get_if<render::PinnedSmokeNoiseTable>(&loaded);
    if (table == nullptr) {
        const auto &error = std::get<render::PinnedWheelTextureError>(loaded);
        if (error.code == render::PinnedWheelTextureErrorCode::digest_mismatch)
            throw std::runtime_error("smoke noise executable SHA-256 is not the pinned build");
        throw std::runtime_error("could not read pinned executable smoke noise table");
    }
    return *table;
}

[[nodiscard]] LoadedVehicle
load_vehicle(DatFile &dat, std::size_t model, std::int32_t variant,
             const std::optional<render::PinnedWheelTexture> &wheel_texture) {
    const auto resource_id = formats::asphalt_duell_vehicle_model_resource_id(model, variant);
    if (!resource_id) throw std::runtime_error("unsupported vehicle model or variant");
    auto encoded = dat.read(*resource_id, formats::asphalt_duell_mesh_max_payload_size, "vehicle");
    const auto decoded = formats::decode_asphalt_duell_mesh_payload(encoded);
    const auto *payload = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (payload == nullptr)
        throw std::runtime_error("vehicle mesh payload decoder rejected the resource");
    const auto prepared_mesh = render::prepare_vehicle_mesh(*payload);
    const auto *mesh = std::get_if<render::VehicleMesh>(&prepared_mesh);
    if (mesh == nullptr)
        throw std::runtime_error("vehicle geometry preparation rejected the resource");
    std::optional<PreparedRaceBodySource> prepared_race_body_source;
    std::optional<render::NativePickerProjection> race_projection;
    const bool canonical_a1_vehicle = model == canonical_vehicle_model;
    if (payload->mode == 1U && mesh->native_wheels) {
        // Renderer +0x2e0 is the sixth stack argument of the mode-1 loader
        // FUN_00417ae0 (stored at VA 0x417af9). Its callers pass 0 (0x424d3b) or a
        // table that is 0 for model rows 0-6 (0x41e4b5), and live B1 captures read
        // +0x2e0 == 0 for models 1 and 4. The earlier "source minimum" inference
        // matched only DAT 261 and shifted other models vertically.
        // Caller table at VA 0x41e3c6-0x41e3f7 (indexed by the model row): 0 for
        // rows 0-6 and -89 (0xffffffa7) for row 7; live +0x2e0 reads: 0 (models
        // 1, 4, 6) and 0xffffffa7 (model 7).
        const std::int32_t z_alignment_reference = model == 7U ? -89 : 0;
        const auto prepared_body =
            render::prepare_native_race_body_source_vertices(*payload, z_alignment_reference, true);
        const auto *source = std::get_if<render::NativeRaceBodyPreparedVertices>(&prepared_body);
        if (source == nullptr) {
            if (canonical_a1_vehicle) {
                throw std::runtime_error(
                    "canonical A1 vehicle source translation could not be prepared");
            }
        } else {
            prepared_race_body_source = PreparedRaceBodySource{*source, z_alignment_reference};
            if (canonical_a1_vehicle &&
                (source->translation.x != 0 || source->translation.y != 138 ||
                 source->translation.z != 0)) {
                throw std::runtime_error(
                    "A1 DAT 261 source translation differs from captured (0,138,0)");
            }

            const auto main_matrix = captured_a1_main_matrix();
            const auto face_orientation_matrix = captured_a1_face_orientation_matrix();
            const auto projected_result = render::project_native_race_vehicle_zero_angle(
                *payload, *mesh->native_wheels, main_matrix, z_alignment_reference,
                face_orientation_matrix);
            const auto *projected = std::get_if<render::NativePickerProjection>(&projected_result);
            if (projected != nullptr) {
                auto placed = *projected;
                const auto clipping_succeeded = render::apply_native_main_viewport_mode1(
                    placed, static_cast<std::int32_t>(raster_width),
                    static_cast<std::int32_t>(raster_height), captured_a1_viewport_offset_x,
                    captured_a1_viewport_offset_y);
                if (clipping_succeeded) {
                    if (canonical_a1_vehicle &&
                        (placed.bounds.x_origin != 285 || placed.bounds.y_origin != 202 ||
                         placed.bounds.width != 170 || placed.bounds.height != 36)) {
                        throw std::runtime_error(
                            "captured A1 full vehicle bounds differ from (285,202,170,36)");
                    }
                    race_projection = std::move(placed);
                } else if (canonical_a1_vehicle) {
                    throw std::runtime_error(
                        "captured A1 vehicle projection was clipped out of view");
                }
            } else if (canonical_a1_vehicle) {
                throw std::runtime_error(
                    "captured A1 body and wheel projection could not be prepared");
            }
        }
    } else if (canonical_a1_vehicle) {
        throw std::runtime_error("canonical A1 vehicle lacks mode-1 body or wheel source data");
    }
    const auto prepared_material = render::prepare_material_diagnostic(*payload);
    const auto *material = std::get_if<render::DiagnosticMaterial>(&prepared_material);
    if (material == nullptr)
        throw std::runtime_error("vehicle material preparation rejected the resource");
    auto material_copy = *material;
    if (wheel_texture && !render::append_pinned_wheel_texture(material_copy, *wheel_texture))
        throw std::runtime_error("pinned wheel texture could not bind its palette");
    auto race_mesh = *mesh;
    if (!render::apply_original_vehicle_race_face_colors(race_mesh, *payload, model))
        throw std::runtime_error("vehicle race face-color substitution failed");
    return {model,
            variant,
            *resource_id,
            std::move(encoded),
            *payload,
            std::move(race_mesh),
            std::move(material_copy),
            std::move(prepared_race_body_source),
            std::move(race_projection)};
}

} // namespace mcr::app::race

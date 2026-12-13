#pragma once

#include "dat.hpp"
#include "race/options.hpp"

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::app::race {

struct PreparedRaceBodySource {
    render::NativeRaceBodyPreparedVertices prepared_vertices;
    std::int32_t z_alignment_reference{};
};

// payload borrows encoded_payload, including for race pose projection.
struct LoadedVehicle {
    std::size_t model{};
    std::int32_t variant{};
    std::size_t dat_resource{};
    std::vector<std::byte> encoded_payload;
    formats::AsphaltDuellMeshPayloadView payload;
    render::VehicleMesh mesh;
    render::DiagnosticMaterial material;
    std::optional<PreparedRaceBodySource> prepared_race_body_source;
    std::optional<render::NativePickerProjection> race_projection;
};

[[nodiscard]] LoadedVehicle
load_vehicle(DatFile &dat, std::size_t model, std::int32_t variant,
             const std::optional<render::PinnedWheelTexture> &wheel_texture);
[[nodiscard]] std::optional<render::PinnedWheelTexture> load_wheel_texture(const Options &options);
[[nodiscard]] render::PinnedSmokeNoiseTable load_smoke_noise_table(const Options &options);

} // namespace mcr::app::race

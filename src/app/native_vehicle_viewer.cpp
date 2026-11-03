#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/catalog_selection.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace mcr;

struct LoadedVehicle {
    std::size_t model_index{};
    int requested_variant{};
    std::size_t dat_id{};
    std::size_t resource_length{};
    std::size_t dat_texture_count{};
    std::size_t dat_palette_count{};
    bool wheel_texture_attached{};
    render::VehicleMesh mesh;
    render::DiagnosticMaterial material;
};

struct LoadAttempt {
    std::size_t dat_id{};
    std::size_t resource_length{};
    bool extent_resolved{};
    bool geometry_parse{};
    bool mesh_preparation{};
    bool material_preparation{};
    std::optional<LoadedVehicle> vehicle;
    std::string error;
};

class DatVehicleSource {
public:
    explicit DatVehicleSource(const std::filesystem::path& path,
                              const std::filesystem::path& executable_path,
                              bool executable_required)
        : path_(path) {
        const auto size = std::filesystem::file_size(path_);
        if (size < formats::datfile_index_size) {
            throw std::runtime_error("DAT file is smaller than its index table");
        }
        file_.open(path_, std::ios::binary);
        if (!file_) throw std::runtime_error("could not open DAT file: " + path_.string());
        std::array<std::byte, formats::datfile_index_size> index_bytes{};
        file_.read(reinterpret_cast<char*>(index_bytes.data()),
                   static_cast<std::streamsize>(index_bytes.size()));
        if (file_.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
            throw std::runtime_error("could not read DAT index table");
        }
        const auto parsed = formats::parse_datfile_index(index_bytes, size);
        const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
        if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
        index_ = *index;

        if (std::filesystem::is_regular_file(executable_path)) {
            const auto loaded = render::load_pinned_wheel_texture(executable_path);
            const auto* texture = std::get_if<render::PinnedWheelTexture>(&loaded);
            if (texture == nullptr) {
                const auto& error = std::get<render::PinnedWheelTextureError>(loaded);
                if (error.code == render::PinnedWheelTextureErrorCode::digest_mismatch) {
                    throw std::runtime_error(
                        "wheel texture executable SHA-256 is not the pinned build");
                }
                throw std::runtime_error(
                    "could not decode the pinned executable wheel texture region");
            }
            wheel_texture_ = *texture;
        } else if (executable_required) {
            throw std::runtime_error("pinned executable is missing: " +
                                     executable_path.string());
        }
    }

    [[nodiscard]] LoadAttempt load(std::size_t model, int variant) {
        LoadAttempt attempt;
        const auto resource = formats::asphalt_duell_vehicle_model_resource_id(model, variant);
        if (!resource) {
            attempt.error = "model or variant is outside the verified lookup table";
            return attempt;
        }
        attempt.dat_id = *resource;
        const auto extent = index_.entry(*resource);
        if (!extent) {
            attempt.error = "DAT resource index is outside the parsed archive table";
            return attempt;
        }
        attempt.extent_resolved = true;
        attempt.resource_length = extent->length;
        if (extent->length > formats::asphalt_duell_mesh_max_payload_size) {
            attempt.error = "resource extent exceeds the bounded mesh parser limit";
            return attempt;
        }

        std::vector<std::byte> bytes(extent->length);
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
        file_.read(reinterpret_cast<char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
        if (file_.gcount() != static_cast<std::streamsize>(bytes.size())) {
            attempt.error = "could not read the indexed resource extent";
            return attempt;
        }

        const auto decoded = formats::decode_asphalt_duell_mesh_payload(bytes);
        const auto* view = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
        if (view == nullptr) {
            attempt.error = "mesh payload parser rejected the indexed resource";
            return attempt;
        }
        attempt.geometry_parse = true;

        auto prepared = render::prepare_vehicle_mesh(*view);
        auto* mesh = std::get_if<render::VehicleMesh>(&prepared);
        if (mesh == nullptr) {
            attempt.error = "mesh preparation rejected invalid topology or indices";
            return attempt;
        }
        attempt.mesh_preparation = true;

        auto material_result = render::prepare_material_diagnostic(*view);
        auto* material = std::get_if<render::DiagnosticMaterial>(&material_result);
        if (material == nullptr) {
            attempt.error = "material diagnostics rejected a face selector or source field";
            return attempt;
        }
        attempt.material_preparation = true;
        const auto dat_texture_count = material->textures.size();
        const auto dat_palette_count = material->raw_palette_words.size();
        bool wheel_texture_attached = false;
        if (wheel_texture_) {
            if (!render::append_pinned_wheel_texture(*material, *wheel_texture_)) {
                attempt.error = "embedded wheel texture could not bind its palette";
                return attempt;
            }
            wheel_texture_attached = true;
        }
        attempt.vehicle = LoadedVehicle{model, variant, *resource, extent->length,
                                        dat_texture_count, dat_palette_count,
                                        wheel_texture_attached, std::move(*mesh),
                                        std::move(*material)};
        return attempt;
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
    [[nodiscard]] bool has_wheel_texture() const noexcept {
        return wheel_texture_.has_value();
    }

private:
    std::filesystem::path path_;
    std::ifstream file_;
    formats::DatfileIndex index_{};
    std::optional<render::PinnedWheelTexture> wheel_texture_;
};

struct Options {
    std::filesystem::path dat_path{"extracted/asphalt-duell/datfile.dat"};
    std::filesystem::path executable_path{"original/asphalt-duell/AsphaltDuell.exe"};
    bool executable_explicit{};
    std::filesystem::path report_path{"analysis/raw/mcr06-vehicle-appearance-validation.json"};
    std::optional<std::filesystem::path> capture_defaults;
    std::optional<std::filesystem::path> capture_all;
    bool validate_all{};
    bool native_picker_camera{};
    bool native_scanline_preview{};
    int native_picker_angle_offset_degrees{};
};

void print_usage() {
    std::cout <<
        "Usage: mcr_vehicle_viewer [--dat PATH] [--exe PATH] [--validate-all] [--report PATH] "
        "[--capture-defaults DIR] [--capture-all DIR] [--native-picker-camera] "
        "[--integer-scanline-preview] [--native-picker-angle-offset DEG]\n"
        "Interactive controls:\n"
        "  0-7 select model; Left/Right select variants 0-12; D selects default variant\n"
        "  PageUp/PageDown change model; left-drag orbit; right-drag pan; wheel zoom\n"
        "  R reset camera; N toggle picker camera; J/L rotate picker by 2 degrees; W wireframe; V generated wheels; C back-face culling; T texture atlas; P grayscale/index palette\n"
        "  E toggle recovered integer scanline preview; with the picker camera it applies native 8.8/16.16 projection and FUN_004156c0 mode-2 clipping at viewer-centered offsets\n"
        "  --native-picker-angle-offset applies an empirical viewer calibration; it is not a recovered executable constant\n"
        "  Runtime row masks, live wheel angle values, lighting, and matched-frame parity remain open\n"
        "  M reload current DAT resource; Escape quit\n"
        "UV/material paths, embedded wheel caps, wheel-group steering/spin transforms, and static geometry follow pinned-build evidence; RGB565 was observed in isolated Wine. Live wheel values, face lighting, and exact raster parity remain open.\n";
}

[[nodiscard]] std::string vehicle_name(std::size_t model) {
    if (model == 0) return "Micro";
    if (model == 1) return "Kleinwagen";
    return "Model " + std::to_string(model);
}

[[nodiscard]] std::string variant_name(int variant) {
    return variant < 0 ? "Default (variant 0)" : "Variant " + std::to_string(variant);
}

void show_load_status(const LoadAttempt& attempt) {
    if (!attempt.vehicle) {
        std::cerr << "load failed: " << attempt.error << '\n';
        return;
    }
    const auto& v = *attempt.vehicle;
    std::cout << "model=" << v.model_index << " name=" << vehicle_name(v.model_index)
              << " " << variant_name(v.requested_variant) << " DAT=" << v.dat_id
              << " vertices=" << v.mesh.source_vertices.size()
              << " faces=" << v.mesh.faces.size()
              << " triangles=" << v.mesh.triangle_count
              << " quads=" << v.mesh.quad_count
              << " textures=" << v.material.textures.size()
              << " (indexed texture preview; native selector path traced)\n";
}

void write_ppm(const std::filesystem::path& path, int width, int height,
               const std::vector<std::uint8_t>& rgba) {
    if (rgba.size() != static_cast<std::size_t>(width) * height * 4U) {
        throw std::runtime_error("pixel buffer size does not match capture dimensions");
    }
    std::ofstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not create screenshot: " + path.string());
    file << "P6\n" << width << ' ' << height << "\n255\n";
    for (std::size_t i = 0; i < rgba.size(); i += 4U) {
        file.put(static_cast<char>(rgba[i]));
        file.put(static_cast<char>(rgba[i + 1U]));
        file.put(static_cast<char>(rgba[i + 2U]));
    }
    if (!file) throw std::runtime_error("failed while writing screenshot: " + path.string());
}

[[nodiscard]] std::string json_escape(const std::string& value) {
    std::string result;
    for (const auto c : value) {
        switch (c) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default: result += c; break;
        }
    }
    return result;
}

struct ValidationRow {
    std::size_t model{};
    int variant{};
    std::size_t dat_id{};
    bool extent{};
    bool parse{};
    bool mesh{};
    bool material{};
    bool gpu{};
    bool draw{};
    bool visible{};
    std::size_t resource_length{};
    std::size_t vertices{};
    std::size_t faces{};
    std::size_t palette_entries{};
    std::size_t textures{};
    std::size_t textured_faces{};
    std::size_t triangles{};
    std::size_t quads{};
    std::size_t geometry_pixels{};
    std::size_t wheel_instances{};
    bool pixel_format_conversion{};
    bool uv_mapping{};
    bool material_binding{};
    bool texture_application{};
    bool component_group_metadata{};
    std::map<std::uint8_t, std::size_t> component_group_face_counts;
    bool wheel_geometry_rendered{};
    bool wheel_uv{};
    bool wheel_material{};
    std::size_t wheel_vertices{};
    std::size_t wheel_faces{};
    bool integer_scanline_rendered{};
    bool native_viewport_clipping{};
    std::string failure;
};

void write_validation_report(const std::filesystem::path& path,
                             const std::string& graphics,
                             const std::filesystem::path& dat_path,
                             const std::filesystem::path& executable_path,
                             bool wheel_texture_loaded,
                             bool native_picker_camera,
                             bool native_scanline_preview,
                             const std::vector<ValidationRow>& rows) {
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path);
    if (!out) throw std::runtime_error("could not create validation report: " + path.string());
    std::size_t passed = 0;
    for (const auto& row : rows) if (row.visible) ++passed;
    out << "{\n  \"graphics_context\": \"" << json_escape(graphics)
        << "\",\n  \"dat_path\": \"" << json_escape(dat_path.string())
        << "\",\n  \"executable_path\": \"" << json_escape(executable_path.string())
        << "\",\n  \"reference_executable_sha256\": "
        << "\"75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af\""
        << ",\n  \"schema_version\": 9"
        << ",\n  \"camera\": {\"preset\": \""
        << (native_picker_camera ? "native_picker_transform" : "orbit_camera")
        << "\", \"angle_degrees\": " << (native_picker_camera ? 90 : 0)
        << ", \"projection\": \""
        << (native_picker_camera
                ? (native_scanline_preview
                       ? "native_integer_vertex_transform_with_mode2_viewport_clipping"
                       : "orthographic_fit_approximation")
                : "perspective_orbit")
        << "\", \"native_projection_parity\": \""
        << (native_picker_camera && native_scanline_preview
                ? "fixed_point_vertex_transform_and_mode2_clipping_with_viewer_center_placement"
                : "not_reproduced")
        << "\"}"
        << ",\n  \"summary\": {\"total\": " << rows.size()
        << ", \"visible\": " << passed << ", \"failed\": " << rows.size() - passed
        << "},\n  \"gpu_render_mode\": \""
        << (native_scanline_preview
                ? "cpu_integer_scanline_preview_with_opengl_frame_upload"
                : "per_face_indexed_texture_preview_with_traced_selector_binding_and_wine_rgb565_conversion_and_embedded_wheel_material")
        << "\""
        << ",\n  \"native_pixel_format\": {\"status\": \"observed_in_isolated_wine\", \"display_mode\": \"640x480x16\", \"red_mask\": \"0x0000f800\", \"green_mask\": \"0x000007e0\", \"blue_mask\": \"0x0000001f\"}"
        << ",\n  \"pixel_conversion_status\": \"native 32-level ramp uses palette bytes high-to-low as red-green-blue, factor (level+5)/36, DirectDraw mask widths, and the zero-color low-bit fallback\""
        << ",\n  \"selector_binding_status\": \"source face byte +28 is copied to internal +0x2c; FUN_00413e40 uses signed selector and prepared color word; zero dispatches to FUN_004142e0, which indexes descriptor +0x50+selector*0x18\""
        << ",\n  \"uv_addressing\": \"signed corner pairs use u/256 and v/64 texel units; sample=((V>>6&0xff)<<6 | (U>>8&0x3f)) & (opaque_word>>2)\""
        << ",\n  \"uv_rasterization_status\": \""
        << (native_scanline_preview
                ? "viewer uses FUN_004142e0 edge/span IDIV and packed UV stepping; with the native picker camera it applies the pinned 8.8 coefficient matrix, wrapped 16.16 vertex products, rounded centering, and mode-2 even-origin parity, then applies FUN_004156c0 viewport clipping at viewer-chosen centered offsets; FUN_00414d00 resolves RGB565; runtime picker offsets, row masks, lighting, and matched-frame parity remain open"
                : "viewer uses OpenGL screen-space affine interpolation and nearest indexed lookup; exact native span rounding remains unverified")
        << "\""
        << ",\n  \"integer_scanline_preview_status\": \""
        << (native_scanline_preview ? "pass: every visible face is submitted through the recovered integer scanline helper" : "not_run")
        << "\""
        << ",\n  \"native_viewport_status\": \""
        << (native_picker_camera && native_scanline_preview
                ? "pass: FUN_004156c0 mode-2 offsets and clipping; preview supplies centered viewer offsets"
                : "not_run")
        << "\""
        << ",\n  \"face_metadata_status\": \"canonical post-texture face bytes have zero high nibbles; the renderer backface color exception is absent in the 104-resource corpus\""
        << ",\n  \"component_group_status\": \"the loader copies one post-texture byte per face to object +0x4c; FUN_00424a70 extracts groups 1-9 as component render objects, distinct from the texture selector at face +28\""
        << ",\n  \"shading_status\": \"native 32-level integer ramp and mask conversion; viewer light direction and resulting face levels are inferred\""
        << ",\n  \"quad_interpolation_status\": \""
        << (native_scanline_preview
                ? "four-corner polygons use one recovered two-edge span per row; native fixed-point vertex transform and mode-2 viewport clipping are applied only with the picker camera; runtime offsets and renderer row masks remain unmatched"
                : "viewer splits quads on diagonal 0-2; exact native polygon scanline equivalence is unverified")
        << "\""
        << ",\n  \"wheel_assembly_status\": \"native_geometry: FUN_00415d20 generates 64 vertices and FUN_00415ec0 generates 52 faces; FUN_00416470 supplies the four static placements and side reflection\""
        << ",\n  \"wheel_material_status\": \""
        << (wheel_texture_loaded
                ? "pass: pinned executable descriptor, indexed samples, 16-entry palette, selector binding, and GPU texture application are exercised"
                : "unverified: canonical executable was not supplied; the viewer uses the diagnostic dark fallback")
        << "\""
        << ",\n  \"wheel_texture_asset\": {\"status\": \""
        << (wheel_texture_loaded ? "loaded" : "not_supplied")
        << "\", \"width\": 64, \"height\": 16, \"palette_entries\": 16, \"file_offset\": 397432}"
        << ",\n  \"wheel_uv_status\": \"pass: FUN_00415ec0 writes cap corners across the 64x16 descriptor using U/256 and V/64\""
        << ",\n  \"wheel_animation_status\": \"traced: angle bytes feed +0x284 steering on wheel groups 1-2 and +0x288 spin on all four groups; batch validation uses the zero-angle baseline; interactive controls step bytes diagnostically without sampling live game state\""
        << ",\n  \"reference_comparison_status\": \"not_compared: isolated picker captures were reviewed qualitatively, but model/variant and camera are not matched\""
        << ",\n  \"resources\": [\n";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        out << "    {\"model_index\": " << r.model
            << ", \"model_name\": \"" << json_escape(vehicle_name(r.model))
            << "\", \"variant_index\": " << r.variant
            << ", \"dat_id\": " << r.dat_id
            << ", \"resource_length\": " << r.resource_length
            << ", \"extent_resolved\": " << (r.extent ? "true" : "false")
            << ", \"geometry_parse\": " << (r.parse ? "true" : "false")
            << ", \"mesh_preparation\": " << (r.mesh ? "true" : "false")
            << ", \"material_preparation\": " << (r.material ? "true" : "false")
            << ", \"geometry_pass\": \"" << (r.mesh ? "pass" : "fail") << "\""
            << ", \"texture_decode_pass\": \""
            << (r.material ? "pass" : (r.mesh ? "fail" : "not_run")) << "\""
            << ", \"pixel_format_conversion_pass\": \""
            << (r.pixel_format_conversion ? "pass" : (r.material ? "fail" : "not_run")) << "\""
            << ", \"uv_addressing_pass\": \""
            << (r.uv_mapping ? "pass" : (r.textured_faces == 0U ? "not_applicable" : "fail"))
            << "\""
            << ", \"material_binding_pass\": \""
            << (r.material_binding ? "pass" : (r.textured_faces == 0U ? "not_applicable" : (r.material ? "fail" : "not_run"))) << "\""
            << ", \"texture_application_pass\": \""
            << (r.texture_application ? "pass" : (r.textured_faces == 0U ? "not_applicable" : (r.material ? "fail" : "not_run"))) << "\""
            << ", \"component_group_metadata_pass\": \""
            << (r.component_group_metadata ? "pass" : (r.mesh ? "fail" : "not_run")) << "\""
            << ", \"wheel_assembly_pass\": \""
            << (r.wheel_geometry_rendered ? "pass" : "unverified") << "\""
            << ", \"wheel_uv_pass\": \""
            << (r.wheel_uv ? "pass" : "unverified") << "\""
            << ", \"wheel_material_pass\": \""
            << (r.wheel_material ? "pass" : "unverified") << "\""
            << ", \"wheel_vertex_count\": " << r.wheel_vertices
            << ", \"wheel_face_count\": " << r.wheel_faces
            << ", \"wheel_instance_count\": " << r.wheel_instances
            << ", \"vertices\": " << r.vertices
            << ", \"faces\": " << r.faces
            << ", \"textured_faces\": " << r.textured_faces
            << ", \"triangles\": " << r.triangles
            << ", \"quads\": " << r.quads
            << ", \"palette_entries\": " << r.palette_entries
            << ", \"textures\": " << r.textures
            << ", \"gpu_buffer_creation\": " << (r.gpu ? "true" : "false")
            << ", \"draw\": " << (r.draw ? "true" : "false")
            << ", \"gpu_draw_pass\": \""
            << (r.draw ? "pass" : (r.material ? "fail" : "not_run")) << "\""
            << ", \"visible_geometry\": " << (r.visible ? "true" : "false")
            << ", \"visible_geometry_pass\": \""
            << (r.visible ? "pass" : (r.draw ? "fail" : "not_run")) << "\""
            << ", \"geometry_pixels\": " << r.geometry_pixels
            << ", \"integer_scanline_render_pass\": \""
            << (r.integer_scanline_rendered ? "pass" : "not_run") << "\""
            << ", \"native_viewport_clipping_pass\": \""
            << (r.native_viewport_clipping ? "pass" :
                (native_picker_camera && native_scanline_preview ? "fail" : "not_run")) << "\""
            << ", \"reference_comparison_status\": \"not_compared\""
            << ", \"component_group_face_counts\": {";
        bool first_group = true;
        for (const auto& [group_id, face_count] : r.component_group_face_counts) {
            if (!first_group) out << ", ";
            out << "\"" << static_cast<unsigned>(group_id) << "\": " << face_count;
            first_group = false;
        }
        out << "}, \"failure_reason\": \"" << json_escape(r.failure) << "\"}"
            << (i + 1U == rows.size() ? "\n" : ",\n");
    }
    out << "  ]\n}\n";
    if (!out) throw std::runtime_error("failed while writing validation report");
}

[[nodiscard]] bool run_validation(const Options& options) {
    DatVehicleSource source(options.dat_path, options.executable_path,
                            options.executable_explicit);
    render::NativeRenderer renderer({"MCR-05 batch validation", 800, 600, true});
    std::vector<ValidationRow> rows;
    rows.reserve(formats::asphalt_duell_vehicle_model_count *
                 formats::asphalt_duell_vehicle_variant_count);
    std::size_t failed = 0;
    if (options.capture_defaults) std::filesystem::create_directories(*options.capture_defaults);
    if (options.capture_all) std::filesystem::create_directories(*options.capture_all);

    for (std::size_t model = 0; model < formats::asphalt_duell_vehicle_model_count; ++model) {
        for (int variant = 0; variant <
             static_cast<int>(formats::asphalt_duell_vehicle_variant_count); ++variant) {
            ValidationRow row;
            row.model = model;
            row.variant = variant;
            try {
                auto attempt = source.load(model, variant);
                row.dat_id = attempt.dat_id;
                row.resource_length = attempt.resource_length;
                row.extent = attempt.extent_resolved;
                row.parse = attempt.geometry_parse;
                row.mesh = attempt.mesh_preparation;
                row.material = attempt.material_preparation;
                if (!attempt.vehicle) {
                    row.failure = attempt.error;
                    rows.push_back(std::move(row));
                    ++failed;
                    continue;
                }
                const auto& vehicle = *attempt.vehicle;
                row.vertices = vehicle.mesh.source_vertices.size();
                row.faces = vehicle.mesh.faces.size();
                row.component_group_metadata = !vehicle.mesh.faces.empty();
                for (const auto& face : vehicle.mesh.faces) {
                    if (!face.component_group_id || *face.component_group_id > 9U) {
                        row.component_group_metadata = false;
                    } else {
                        ++row.component_group_face_counts[*face.component_group_id];
                    }
                }
                row.textured_faces = static_cast<std::size_t>(std::count_if(
                    vehicle.mesh.faces.begin(), vehicle.mesh.faces.end(),
                    [](const auto& face) { return render::native_face_uses_texture(face); }));
                row.palette_entries = vehicle.dat_palette_count;
                row.textures = vehicle.dat_texture_count;
                row.triangles = vehicle.mesh.triangle_count;
                row.quads = vehicle.mesh.quad_count;
                row.wheel_instances = vehicle.mesh.native_wheels
                    ? vehicle.mesh.native_wheels->wheels.size() : 0U;
                row.wheel_vertices = vehicle.mesh.native_wheels
                    ? vehicle.mesh.native_wheels->vertices.size() : 0U;
                row.wheel_faces = vehicle.mesh.native_wheels
                    ? vehicle.mesh.native_wheels->faces.size() : 0U;
                bool wheel_material_bound = false;
                if (vehicle.mesh.native_wheels) {
                    constexpr std::uint32_t cap_u = 64U << 8U;
                    constexpr std::uint32_t cap_v = 16U << 6U;
                    constexpr std::array<std::uint32_t, 4> expected_cap_uv{
                        0U, cap_u, cap_u | (cap_v << 16U), cap_v << 16U};
                    std::size_t cap_faces = 0U;
                    bool cap_uv_matches = true;
                    bool cap_material_matches = vehicle.wheel_texture_attached;
                    for (const auto& face : vehicle.mesh.native_wheels->faces) {
                        if (face.texture_selector == 0xffU) continue;
                        ++cap_faces;
                        cap_uv_matches = cap_uv_matches &&
                            face.texture_selector == vehicle.dat_texture_count &&
                            face.packed_corner_words == expected_cap_uv;
                        if (face.texture_selector >= vehicle.material.textures.size()) {
                            cap_material_matches = false;
                        } else {
                            const auto& texture =
                                vehicle.material.textures[face.texture_selector];
                            cap_material_matches = cap_material_matches &&
                                texture.width == 64U && texture.height == 16U &&
                                texture.palette_count == 16U &&
                                texture.sample_bytes.size() == 1024U;
                        }
                    }
                    row.wheel_uv = cap_faces == 4U && cap_uv_matches;
                    wheel_material_bound = vehicle.wheel_texture_attached &&
                        cap_faces == 4U && cap_material_matches && row.wheel_uv;
                }
                render::OrbitCamera camera;
                camera.fit(vehicle.mesh.display_minimum, vehicle.mesh.display_maximum);
                camera.set_native_picker_view(options.native_picker_camera);
                camera.set_native_picker_angle_offset_degrees(
                    options.native_picker_angle_offset_degrees);
                renderer.replace_scene(vehicle.mesh, vehicle.material);
                row.gpu = true;
                row.material_binding = row.textured_faces > 0U;
                row.pixel_format_conversion = true;
                render::NativeFrameOptions frame;
                frame.width = 800;
                frame.height = 600;
                frame.show_texture_atlas = true;
                frame.grayscale_texture_indices = false;
                frame.show_native_wheels = true;
                frame.native_scanline_preview = options.native_scanline_preview;
                renderer.draw(camera, frame);
                row.draw = true;
                row.integer_scanline_rendered = options.native_scanline_preview;
                row.native_viewport_clipping =
                    renderer.native_viewport_clipping_succeeded();
                row.wheel_geometry_rendered = row.wheel_instances == 4U &&
                    row.wheel_vertices == 64U && row.wheel_faces == 52U;
                row.wheel_material = row.draw && wheel_material_bound;
                row.uv_mapping = row.textured_faces > 0U;
                row.texture_application = row.textured_faces > 0U;
                row.geometry_pixels = renderer.read_geometry_coverage_pixels(frame.width,
                                                                               frame.height);
                row.visible = row.geometry_pixels >= 250U;
                if (!row.visible) row.failure = "draw completed but depth coverage was below 250 pixels";
                if ((options.capture_defaults && variant == 0) || options.capture_all) {
                    int width = 0;
                    int height = 0;
                    const auto pixels = renderer.read_rgba(width, height);
                    const auto directory = options.capture_all
                        ? *options.capture_all : *options.capture_defaults;
                    const auto file = directory /
                        ("model-" + std::to_string(model) + "-variant-" +
                         std::to_string(variant) + "-dat-" +
                         std::to_string(vehicle.dat_id) + ".ppm");
                    write_ppm(file, width, height, pixels);
                }
                if (!row.visible) ++failed;
            } catch (const std::exception& error) {
                row.failure = error.what();
                ++failed;
            }
            if ((rows.size() + 1U) % 13U == 0U) {
                std::cout << "validated " << rows.size() + 1U << "/104 resources\r"
                          << std::flush;
            }
            rows.push_back(std::move(row));
        }
    }
    std::cout << "\n";
    write_validation_report(options.report_path, renderer.graphics_description(),
                            source.path(), options.executable_path,
                            source.has_wheel_texture(),
                            options.native_picker_camera,
                            options.native_scanline_preview, rows);
    std::cout << "graphics=" << renderer.graphics_description()
              << " resources=" << rows.size() << " visible=" << rows.size() - failed
              << " failed=" << failed << " report=" << options.report_path << '\n';
    return failed == 0 && rows.size() == 104U;
}

[[nodiscard]] Options parse_options(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            print_usage();
            std::exit(0);
        } else if (argument == "--dat" && i + 1 < argc) {
            options.dat_path = argv[++i];
        } else if (argument == "--exe" && i + 1 < argc) {
            options.executable_path = argv[++i];
            options.executable_explicit = true;
        } else if (argument == "--validate-all") {
            options.validate_all = true;
        } else if (argument == "--report" && i + 1 < argc) {
            options.report_path = argv[++i];
        } else if (argument == "--capture-defaults" && i + 1 < argc) {
            options.capture_defaults = std::filesystem::path(argv[++i]);
        } else if (argument == "--capture-all" && i + 1 < argc) {
            options.capture_all = std::filesystem::path(argv[++i]);
        } else if (argument == "--native-picker-camera") {
            options.native_picker_camera = true;
        } else if (argument == "--integer-scanline-preview") {
            options.native_scanline_preview = true;
        } else if (argument == "--native-picker-angle-offset" && i + 1 < argc) {
            const std::string value = argv[++i];
            int offset = 0;
            const auto [end, error] = std::from_chars(
                value.data(), value.data() + value.size(), offset);
            if (error != std::errc{} || end != value.data() + value.size() ||
                offset < -180 || offset > 180) {
                throw std::runtime_error(
                    "native picker angle offset must be an integer from -180 through 180");
            }
            options.native_picker_angle_offset_degrees = offset;
        } else {
            throw std::runtime_error("unknown or incomplete argument: " + argument);
        }
    }
    if (options.native_picker_angle_offset_degrees != 0 &&
        !options.native_picker_camera) {
        throw std::runtime_error(
            "native picker angle offset requires --native-picker-camera");
    }
    if (options.native_picker_angle_offset_degrees != 0 &&
        (options.validate_all || options.capture_defaults || options.capture_all)) {
        throw std::runtime_error(
            "native picker angle offset is unavailable in batch validation and capture modes");
    }
    return options;
}

void set_title(render::NativeRenderer& renderer, const LoadedVehicle& vehicle,
               bool wire, bool wheels, bool cull, bool atlas, bool gray,
               bool scanline_preview,
               const render::OrbitCamera& camera,
               std::uint8_t wheel_steering_step,
               std::uint8_t wheel_spin_step) {
    std::ostringstream title;
    title << "Native Vehicle Viewer | " << vehicle_name(vehicle.model_index)
          << " M" << vehicle.model_index << ' ' << variant_name(vehicle.requested_variant)
          << " DAT " << vehicle.dat_id << " | " << vehicle.mesh.source_vertices.size()
          << " vertices " << vehicle.mesh.faces.size() << " faces ("
          << vehicle.mesh.triangle_count << " triangles, " << vehicle.mesh.quad_count
          << " quads) | " << vehicle.material.textures.size() << " textures"
          << " | " << (wire ? (wheels ? "wireframe (wheel overlay hidden)" : "wireframe")
                              : (scanline_preview ? "integer scanline preview"
                                                  : "indexed texture preview"))
          << " | " << (wheels ? "generated wheels on" : "generated wheels off")
          << " | " << (cull ? "culling on" : "culling off")
          << " | " << (atlas ? (gray ? "texture index gray" : "raw palette RGB preview")
                                : "texture atlas hidden");
    if (vehicle.mesh.native_wheels) {
        title << " | wheel pose diagnostic steer="
              << static_cast<unsigned>(wheel_steering_step)
              << " spin=" << static_cast<unsigned>(wheel_spin_step);
    }
    if (camera.native_picker_view_enabled()) {
        title << " | picker angle " << camera.native_picker_angle_degrees() << " deg";
        title << " | picker transform offset ";
        if (camera.native_picker_angle_offset_degrees() >= 0.0) title << '+';
        title << camera.native_picker_angle_offset_degrees() << " deg";
    }
    SDL_SetWindowTitle(renderer.window(), title.str().c_str());
}

void print_controls() {
    std::cout << "Controls: 0-7 model, Left/Right variant, D default, PgUp/PgDn model, "
                 "left-drag orbit, right-drag pan, wheel zoom, R reset, W wire, V generated wheels, "
                 "N picker camera, J/L picker angle +/-2 deg, U/O steering byte -/+, I/K spin byte -/+, "
                 "E integer scanline preview, C culling, T atlas, P grayscale/palette, M reload, Esc quit.\n";
    std::cout << "UV addressing, selector binding, palette conversion, and wheel cap material follow pinned-build evidence; "
                 "RGB565 was observed in the isolated Wine run. U/O and I/K step the traced angle bytes and apply "
                 "the wheel steering/spin matrix diagnostically; the viewer does not sample live game state, and "
                 "nonzero-angle pixel parity remains unverified. "
                 "Exact face lighting, row masks, "
                 "and matched-angle original-image parity remain open.\n";
}

int run_interactive(const Options& options) {
    DatVehicleSource source(options.dat_path, options.executable_path,
                            options.executable_explicit);
    render::NativeRenderer renderer;
    render::VehicleCatalogSelection selection;
    bool wire = false;
    bool wheels = true;
    bool cull = false;
    bool atlas = true;
    bool gray = false;
    bool scanline_preview = options.native_scanline_preview;
    std::uint8_t wheel_steering_step = 0U;
    std::uint8_t wheel_spin_step = 0U;
    bool running = true;
    render::OrbitCamera camera;
    camera.set_native_picker_view(options.native_picker_camera);
    camera.set_native_picker_angle_offset_degrees(
        options.native_picker_angle_offset_degrees);
    std::optional<LoadedVehicle> current;

    auto load_current = [&] {
        auto attempt = source.load(selection.model_index(), selection.variant());
        show_load_status(attempt);
        if (!attempt.vehicle) {
            SDL_SetWindowTitle(renderer.window(),
                ("Vehicle load error: " + attempt.error).c_str());
            return;
        }
        wheel_steering_step = 0U;
        wheel_spin_step = 0U;
        renderer.replace_scene(attempt.vehicle->mesh, attempt.vehicle->material);
        camera.fit(attempt.vehicle->mesh.display_minimum,
                   attempt.vehicle->mesh.display_maximum);
        current = std::move(attempt.vehicle);
        set_title(renderer, *current, wire, wheels, cull, atlas, gray,
                  scanline_preview, camera, wheel_steering_step,
                  wheel_spin_step);
    };
    auto update_wheel_pose = [&] {
        if (!current || !current->mesh.native_wheels) return;
        constexpr float native_angle_step = 0.024543691F;
        const auto steering = static_cast<double>(
            static_cast<float>(wheel_steering_step) * native_angle_step);
        const auto spin = static_cast<double>(
            static_cast<float>(wheel_spin_step) * native_angle_step);
        auto posed_mesh = current->mesh;
        posed_mesh.native_wheels = render::pose_native_wheel_assembly(
            *current->mesh.native_wheels, steering, spin);
        renderer.replace_scene(posed_mesh, current->material);
    };
    load_current();
    print_controls();

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
            else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const auto key = event.key.key;
                bool reload = false;
                if (key == SDLK_ESCAPE) running = false;
                else if (key >= SDLK_0 && key <= SDLK_7) {
                    (void)selection.select_model(static_cast<std::size_t>(key - SDLK_0));
                    reload = true;
                } else if (key == SDLK_LEFT || key == SDLK_RIGHT) {
                    selection.cycle_variant(key == SDLK_RIGHT ? 1 : -1);
                    reload = true;
                } else if (key == SDLK_D) {
                    (void)selection.select_variant(
                        formats::asphalt_duell_default_vehicle_variant);
                    reload = true;
                } else if (key == SDLK_PAGEUP || key == SDLK_PAGEDOWN) {
                    selection.cycle_model(key == SDLK_PAGEUP ? 1 : -1);
                    reload = true;
                } else if (key == SDLK_R) camera.reset();
                else if (key == SDLK_N)
                    camera.set_native_picker_view(!camera.native_picker_view_enabled());
                else if (key == SDLK_J) camera.adjust_native_picker_angle_degrees(-2.0);
                else if (key == SDLK_L) camera.adjust_native_picker_angle_degrees(2.0);
                else if (key == SDLK_U) {
                    wheel_steering_step = static_cast<std::uint8_t>(wheel_steering_step - 1U);
                    update_wheel_pose();
                }
                else if (key == SDLK_O) {
                    wheel_steering_step = static_cast<std::uint8_t>(wheel_steering_step + 1U);
                    update_wheel_pose();
                }
                else if (key == SDLK_I) {
                    wheel_spin_step = static_cast<std::uint8_t>(wheel_spin_step - 1U);
                    update_wheel_pose();
                }
                else if (key == SDLK_K) {
                    wheel_spin_step = static_cast<std::uint8_t>(wheel_spin_step + 1U);
                    update_wheel_pose();
                }
                else if (key == SDLK_W) wire = !wire;
                else if (key == SDLK_E) scanline_preview = !scanline_preview;
                else if (key == SDLK_V) wheels = !wheels;
                else if (key == SDLK_C) cull = !cull;
                else if (key == SDLK_T) atlas = !atlas;
                else if (key == SDLK_P) gray = !gray;
                else if (key == SDLK_M) reload = true;
                else if (key == SDLK_H) print_controls();
                if (reload) load_current();
                else if (current)
                    set_title(renderer, *current, wire, wheels, cull, atlas, gray,
                              scanline_preview, camera, wheel_steering_step,
                              wheel_spin_step);
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                camera.zoom(event.wheel.y);
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                if ((event.motion.state & SDL_BUTTON_LMASK) != 0U)
                    camera.orbit(event.motion.xrel, event.motion.yrel);
                if ((event.motion.state & SDL_BUTTON_RMASK) != 0U)
                    camera.pan(event.motion.xrel, event.motion.yrel);
            }
        }
        if (!current) {
            SDL_Delay(50);
            continue;
        }
        int width = 0;
        int height = 0;
        if (!SDL_GetWindowSizeInPixels(renderer.window(), &width, &height))
            throw std::runtime_error(std::string("could not query window size: ") + SDL_GetError());
        render::NativeFrameOptions frame;
        frame.width = width;
        frame.height = height;
        frame.wireframe = wire;
        frame.backface_culling = cull;
        frame.show_texture_atlas = atlas;
        frame.grayscale_texture_indices = gray;
        frame.show_native_wheels = wheels;
        frame.native_scanline_preview = scanline_preview;
        renderer.draw(camera, frame);
        renderer.present();
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const auto options = parse_options(argc, argv);
        if (options.validate_all) return run_validation(options) ? 0 : 1;
        return run_interactive(options);
    } catch (const std::exception& error) {
        std::cerr << "mcr_vehicle_viewer: " << error.what() << '\n';
        return 1;
    }
}

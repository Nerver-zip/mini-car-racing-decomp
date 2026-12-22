#include "models.hpp"

#include "race/scene/projection.hpp"

#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/vehicle_indicator.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <variant>

namespace mcr::app::race {
namespace {

constexpr double fine = 16.0; // screen rows per game pixel in the projections

std::array<float, 2> texel(std::uint32_t packed) {
    const auto part = [&](unsigned shift) {
        return static_cast<float>(
            std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(packed >> shift & 0xffffU)));
    };
    return {part(0U) / 256.0F, part(16U) / 64.0F};
}

hd::Vertex face_corner(hd::Point at, std::uint32_t packed, const hd::Image *image,
                       std::array<float, 3> flat, float light) {
    const auto uv = texel(packed);
    return {{static_cast<float>(at[0]), static_cast<float>(at[1])},
            {image ? uv[0] / image->w : 0.0F, image ? uv[1] / image->h : 0.0F},
            {flat[0], flat[1], flat[2], 1.0F},
            {static_cast<float>(at[0]), static_cast<float>(at[1])},
            {light, image ? 1.0F : 0.0F}};
}

void measure(Model &model) {
    double left = std::numeric_limits<double>::max(), top = left, right = -left, bottom = -left;
    for (const auto &face : model.faces)
        for (std::size_t i = 0; i < face.count; ++i) {
            const auto &p = face.corners[i].pos;
            left = std::min<double>(left, p[0]), right = std::max<double>(right, p[0]);
            top = std::min<double>(top, p[1]), bottom = std::max<double>(bottom, p[1]);
        }
    model.bounds = {left, top, std::max(0.0, right - left), std::max(0.0, bottom - top)};
}

std::array<float, 3> shades(const std::array<std::uint8_t, 3> &rgb) {
    return {rgb[0] / 255.0F, rgb[1] / 255.0F, rgb[2] / 255.0F};
}

} // namespace

namespace {

// `place` turns a projected vertex into game pixels.
template <class Place>
void add_faces(Model &model, const render::NativePickerProjection &shown,
               const LoadedVehicle &vehicle, hd::ArtStore &art, const Place &place) {
    std::size_t order = 0;
    const auto add = [&](const auto &face, std::uint32_t base, int texture,
                         std::array<float, 3> flat) {
        const auto index = order++;
        if (index < shown.native_face_visibility.size() && !shown.native_face_visibility[index])
            return;
        Model::Face out;
        out.count = static_cast<std::uint8_t>(face.corner_count);
        out.image = texture >= 0 ? art.find(vehicle.dat_resource, static_cast<std::size_t>(texture))
                                 : nullptr;
        const float light = index < shown.native_face_light_levels.size()
                                ? shown.native_face_light_levels[index]
                                : 31.0F;
        for (std::size_t i = 0; i < face.corner_count; ++i) {
            const auto &v = shown.vertices.at(base + face.vertex_indices[i]);
            out.depth += static_cast<double>(v.z_16_16) / face.corner_count;
            out.corners[i] =
                face_corner(place(v), face.packed_corner_words[i], out.image, flat, light);
        }
        model.faces.push_back(out);
    };
    for (const auto &face : vehicle.mesh.faces)
        add(face, 0U, render::native_face_uses_texture(face) ? face.texture_selector : -1,
            {face.raw_color_components[0] / 255.0F, face.raw_color_components[1] / 255.0F,
             face.raw_color_components[2] / 255.0F});
    const auto wheels = static_cast<std::uint32_t>(vehicle.mesh.source_vertices.size());
    for (const auto &face : vehicle.mesh.native_wheels->faces)
        add(face, wheels,
            face.texture_selector < vehicle.material.textures.size() ? face.texture_selector : -1,
            face.texture_selector == 0xffU ? std::array{0.018F, 0.019F, 0.020F}
                                           : std::array{0.105F, 0.108F, 0.112F});
    // Far faces first; of equal ones the original draws the later one first.
    std::reverse(model.faces.begin(), model.faces.end());
    std::stable_sort(model.faces.begin(), model.faces.end(),
                     [](const auto &a, const auto &b) { return a.depth < b.depth; });
    measure(model);
}

} // namespace

std::optional<CarModel> car_model(const LoadedVehicle &vehicle, const CarPose &pose,
                                  hd::ArtStore &art) {
    if (!vehicle.mesh.native_wheels || !vehicle.prepared_race_body_source) return std::nullopt;
    auto matrix = captured_a1_main_matrix();
    // The projection doubles its columns by itself.
    for (std::size_t i = 0; i < 4U; ++i) matrix[i] *= 8.0F, matrix[4U + i] *= 16.0F;
    const auto result = render::project_native_race_vehicle_pose(
        vehicle.payload, *vehicle.mesh.native_wheels, matrix,
        vehicle.prepared_race_body_source->z_alignment_reference, pose.heading, pose.steer,
        pose.spin, captured_a1_face_orientation_matrix(), captured_a1_light, pose.pitch, pose.roll);
    const auto *shown = std::get_if<render::NativePickerProjection>(&result);
    if (!shown || !shown->reference_anchor.valid) return std::nullopt;
    const auto &anchor = shown->reference_anchor;
    CarModel car;
    car.layer = pose.layer;
    car.origin = {(shown->bounds.x_origin + anchor.x_16_16 / 65536.0) / fine,
                  static_cast<double>(shown->bounds.y_origin + anchor.y) / fine};
    add_faces(car, *shown, vehicle, art, [&](const auto &v) {
        return hd::Point{
            pose.at[0] + (static_cast<double>(v.x_16_16) - anchor.x_16_16) / 65536.0 / fine,
            pose.at[1] + (static_cast<double>(v.y) - anchor.y) / fine};
    });
    return car;
}

std::optional<Model> picker_model(const LoadedVehicle &vehicle, double degrees, hd::Point at,
                                  hd::ArtStore &art) {
    if (!vehicle.mesh.native_wheels) return std::nullopt;
    auto matrix = render::native_picker_projection_matrix(degrees);
    for (std::size_t i = 0; i < 8U; ++i) matrix[i] *= 16.0F;
    const auto result = render::project_native_picker_vehicle(
        vehicle.payload, *vehicle.mesh.native_wheels, matrix,
        render::native_picker_orientation_matrix(degrees), vehicle.model == 7U ? -89 : 0);
    const auto *shown = std::get_if<render::NativePickerProjection>(&result);
    if (!shown) return std::nullopt;
    Model model;
    // The picker counts half pixels: its bounds, and the vertices inside them.
    add_faces(model, *shown, vehicle, art, [&](const auto &v) {
        return hd::Point{at[0] + (shown->bounds.x_origin + v.x_16_16 / 65536.0) / (2 * fine),
                         at[1] + (shown->bounds.y_origin + v.y) / (2.0 * fine)};
    });
    return model;
}

std::optional<std::array<hd::Point, 4>> car_shadow(const LoadedVehicle &vehicle,
                                                   const CarModel &car, const CarPose &pose,
                                                   const render::NativeRaceShadowPose &shadow) {
    // The sun shift is not part of the matrix, so it is taken off before the
    // division by the finer rows and added after it.
    auto ground = captured_a1_main_matrix();
    for (std::size_t i = 0; i < 8U; ++i) ground[i] *= 16.0F;
    constexpr int middle = 10000;
    const auto &body = *vehicle.prepared_race_body_source;
    const auto shown = render::project_native_race_ground_shadow(
        vehicle.payload, *vehicle.mesh.native_wheels, ground, body.z_alignment_reference,
        pose.heading, shadow.pitch, shadow.roll, shadow.height_above_ground, middle, middle,
        2 * middle, 2 * middle);
    if (!shown) return std::nullopt;
    const double lift = std::bit_cast<float>(vehicle.payload.header_words[4U]) +
                        body.prepared_vertices.translation.z / 256.0;
    const double shift = 100.0 * (-lift * 0.1 - shadow.height_above_ground);
    std::array<hd::Point, 4> corners;
    for (std::size_t i = 0; i < 4U; ++i) {
        const double x = shown->polygon[i].x_16_16 / 65536.0 - middle;
        const double y = static_cast<double>(shown->polygon[i].y) - middle;
        corners[i] = {pose.at[0] + (x - shift) / fine + shift - car.origin[0],
                      pose.at[1] + (y + shift) / fine - shift - car.origin[1]};
    }
    return corners;
}

Model part_model(const DestructionRenderMesh &mesh, const std::array<float, 16> &view_matrix,
                 std::array<std::int16_t, 3> angles, hd::Point at, hd::Layer layer,
                 const FaceArt &art) {
    const auto m = render::destruction_mesh_instance_matrix(view_matrix, 1.0, angles);
    const auto o = render::destruction_mesh_instance_matrix(captured_a1_face_orientation_matrix(),
                                                            1.0, angles);
    std::array<std::int32_t, 12U> turn{};
    for (std::size_t i = 0; i < turn.size(); ++i)
        turn[i] = render::native_projection_coefficient_to_8_8(static_cast<float>(o[i]));
    const auto row = [&](const auto &v, std::size_t r) {
        return (m[r] * v[0] + m[r + 1U] * v[1] + m[r + 2U] * v[2]) / 256.0 + m[r + 3U];
    };
    Model model;
    model.layer = layer;
    for (const auto &face : mesh.faces) {
        if (face.corner_count < 3U || face.corner_count > 4U) continue;
        const auto whole = [&](std::size_t i) {
            const auto &v = mesh.vertices.at(face.vertex_indices[i]).position;
            return std::array{static_cast<std::int32_t>(v[0]), static_cast<std::int32_t>(v[1]),
                              static_cast<std::int32_t>(v[2])};
        };
        const auto normal = render::destruction_mesh_face_normal(whole(0), whole(1), whole(2));
        const auto facing = std::int64_t{normal[0]} * turn[8] + std::int64_t{normal[1]} * turn[9] +
                            std::int64_t{normal[2]} * turn[10];
        const bool two_sided = render::destruction_face_two_sided(face.backface_flags);
        if (facing < 0 && !two_sided) continue;
        const bool back = render::destruction_face_backface_exception(facing, face.backface_flags);
        const float light =
            render::native_face_light_level(normal, turn, captured_a1_light, two_sided);
        Model::Face out;
        out.count = face.corner_count;
        out.image = art && render::destruction_face_uses_texture(face.texture_selector, back)
                        ? art(face.texture_selector)
                        : nullptr;
        for (std::size_t i = 0; i < face.corner_count; ++i) {
            const auto &v = mesh.vertices[face.vertex_indices[i]].position;
            out.depth += row(v, 8U) / face.corner_count;
            const hd::Point p{at[0] + row(v, 0U) / render::kGoodSamples.horizontal,
                              at[1] - row(v, 4U) / render::kGoodSamples.vertical};
            out.corners[i] =
                face_corner(p, face.packed_corner_words[i], out.image, shades(face.color), light);
        }
        model.faces.push_back(out);
    }
    std::reverse(model.faces.begin(), model.faces.end());
    std::stable_sort(model.faces.begin(), model.faces.end(),
                     [](const auto &a, const auto &b) { return a.depth < b.depth; });
    measure(model);
    return model;
}

DestructionRenderMesh part_mesh(const RaceSprites::ProjectileMesh &mesh) {
    DestructionRenderMesh result;
    for (const auto &v : mesh.vertices)
        result.vertices.push_back({{static_cast<double>(v[0]), static_cast<double>(v[1]),
                                    static_cast<double>(v[2])}});
    for (const auto &face : mesh.faces) {
        DestructionRenderFace out;
        std::copy(face.vertices.begin(), face.vertices.end(), out.vertex_indices.begin());
        out.color = face.color;
        out.corner_count = face.corner_count;
        out.backface_flags = face.flags;
        result.faces.push_back(out);
    }
    return result;
}

Model arrow_model(std::span<const float, 16> camera, std::array<float, 3> angles, hd::Point at,
                  std::array<std::uint8_t, 3> rgb) {
    angles[0] += render::kVehicleIndicatorQuarterTurn;
    const auto m = render::compose_original_scene_transform(camera, angles);
    std::array<hd::Vertex, 7> p{};
    for (std::size_t i = 0; i < p.size(); ++i) {
        const auto &v = render::kVehicleIndicatorLocalVertices[i];
        const auto row = [&](std::size_t r) {
            return (m[r] * v[0] + m[r + 1U] * v[1] + m[r + 2U] * v[2]) / 256.0F;
        };
        p[i] = face_corner({at[0] + row(0U), at[1] - row(4U)}, 0U, nullptr, shades(rgb), 32.0F);
    }
    Model model;
    model.faces.push_back({0, nullptr, 4U, {p[0], p[1], p[2], p[3]}});
    model.faces.push_back({0, nullptr, 3U, {p[4], p[5], p[6], {}}});
    measure(model);
    return model;
}

void ModelPainter::draw(const Model &model, float opacity) {
    const auto scene = painter_.view();
    const auto &b = model.bounds;
    if (model.faces.empty() || b.x > scene.shown.x + scene.shown.width ||
        b.y > scene.shown.y + scene.shown.height || b.x + b.width < scene.shown.x ||
        b.y + b.height < scene.shown.y)
        return;
    // Classic averages the samples of the Car Graphics level. Otherwise four
    // samples of a picture twice as fine give smooth edges at any size.
    const double across = scene.hard ? samples_.horizontal : 2.0 * scene.scale();
    const double down = scene.hard ? samples_.vertical : across;
    const double left = std::floor(b.x) - 1.0, top = std::floor(b.y) - 1.0;
    const int most = painter_.largest_texture();
    const auto pixels = [&](double end, double start, double scale) {
        return std::clamp(static_cast<int>(std::ceil((std::ceil(end) + 1.0 - start) * scale)), 1,
                          most);
    };
    const int width = pixels(b.x + b.width, left, across);
    const int height = pixels(b.y + b.height, top, down);
    const auto roomy = [&](int wanted, int have) {
        return std::min(most, std::max(have, (wanted + 127) / 128 * 128));
    };
    painter_.resize(surface_, roomy(width, surface_.image.width),
                    roomy(height, surface_.image.height), scene.hard ? 1 : 4);
    hd::Painter::View own{painter_.target(surface_), 0, 0, width, height,
                          {left, top, width / across, height / down}, scene.hard, scene.filtered};
    painter_.view(own);
    painter_.clear({0, 0, 0, 0});
    for (const auto &face : model.faces) {
        const auto &c = face.corners;
        if (face.count == 4U)
            painter_.quad(hd::Paint::face, face.image, c, model.layer);
        else
            painter_.draw(hd::Paint::face, face.image, std::array{c[0], c[1], c[2]}, model.layer);
    }
    painter_.finish(surface_, width, height);
    painter_.view(scene);
    const double w = surface_.image.width, h = surface_.image.height;
    painter_.rectangle(hd::Paint::sprite, &surface_.image, own.shown,
                       {opacity, opacity, opacity, opacity}, model.layer,
                       {0, 1, width / w, -height / h});
    painter_.flush(); // before the surface is used again
}

} // namespace mcr::app::race

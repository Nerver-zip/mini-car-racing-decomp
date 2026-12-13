#include "compositor.hpp"
#include "projection.hpp"

#include "mcr/render/explosion_overlay.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::app::race {

// Optional destruction comparisons selected by MCR_DESTRUCTION_*.
void RaceCompositor::draw_mesh_experiment(std::array<float, 2U> offsets) {
    // Type-0 destruction meshes: the five static debris
    // blocks decoded from the pinned executable. Each
    // particle is a flat-shaded triangle mesh; painter
    // sort the triangles far-to-near.
    static bool logged_mesh_path = false;
    if (!logged_mesh_path) {
        logged_mesh_path = true;
        std::cout << "destruction_mesh_path=active\n";
    }
    double mesh_scale = 0.002;
    if (const char *scale_env = std::getenv("MCR_DESTRUCTION_MESH_SCALE")) {
        mesh_scale = std::atof(scale_env);
    }
    double depth_sign = 1.0;
    if (const char *sign_env = std::getenv("MCR_DESTRUCTION_MESH_DEPTH_SIGN")) {
        depth_sign = std::atof(sign_env);
    }
    struct MeshScreenVertex {
        double x{};
        double y{};
        double depth{};
        std::array<double, 3U> world{};
        bool valid{};
    };
    struct MeshTriangle {
        std::array<double, 6U> screen{};
        double depth{};
        std::uint16_t color{};
    };
    const auto &meshes = viewer.destruction_assets->meshes;
    std::vector<MeshTriangle> triangles;
    triangles.reserve(destruction.texture_particles.size() * 64U);
    constexpr std::array<double, 3U> light{-0.35, -0.45, 0.82};
    const auto mesh_for_type = [&](int type) -> const formats::AsphaltDuellDestructionMesh * {
        switch (type) {
        case 5: return &meshes[0U];
        case 6: return &meshes[1U];
        case 7: return &meshes[2U];
        case 8: return &meshes[3U];
        case 9: return &meshes[4U];
        case 10: return nullptr;
        case 11:
        case 12:
        case 13: return &meshes[3U];
        default: return nullptr;
        }
    };
    const auto pack_rgb565 = [](unsigned r, unsigned g, unsigned b) {
        return static_cast<std::uint16_t>(((std::min(255U, r) >> 3U) << 11U) |
                                          ((std::min(255U, g) >> 2U) << 5U) |
                                          (std::min(255U, b) >> 3U));
    };
    for (const auto &p : destruction.texture_particles) {
        if (!p.active) continue;
        const auto *mesh = mesh_for_type(p.type);
        if (mesh == nullptr || mesh->vertices.empty()) {
            continue;
        }
        const double yaw = p.angle;
        const double pitch = p.spin * 8.0;
        const double roll = p.spin * 4.0;
        const double cy = std::cos(yaw);
        const double sy = std::sin(yaw);
        const double cp = std::cos(pitch);
        const double sp = std::sin(pitch);
        const double cr = std::cos(roll);
        const double sr = std::sin(roll);
        std::vector<MeshScreenVertex> projected(mesh->vertices.size());
        for (std::size_t i = 0; i < mesh->vertices.size(); ++i) {
            const auto &v = mesh->vertices[i];
            const double lx = static_cast<double>(v.x) * mesh_scale;
            const double ly = static_cast<double>(v.y) * mesh_scale;
            const double lz = static_cast<double>(v.z) * mesh_scale;
            const double x1 = lx * cy - ly * sy;
            const double y1 = lx * sy + ly * cy;
            const double z1 = lz;
            const double y2 = y1 * cp - z1 * sp;
            const double z2 = y1 * sp + z1 * cp;
            const double x3 = x1 * cr + z2 * sr;
            const double z3 = -x1 * sr + z2 * cr;
            const std::array<double, 3U> world{p.x + x3, p.y + y2, p.z + z3};
            auto &out = projected[i];
            out.world = world;
            const auto screen =
                render::project_original_race_world_point(world, drive.camera_matrix, offsets);
            if (!screen) continue;
            out.x = static_cast<double>((*screen)[0]) - viewer.course.camera[0];
            out.y = static_cast<double>((*screen)[1]) - viewer.course.camera[1];
            out.depth = world[0] * static_cast<double>(drive.camera_matrix[8U]) +
                        world[1] * static_cast<double>(drive.camera_matrix[9U]) +
                        world[2] * static_cast<double>(drive.camera_matrix[10U]) +
                        static_cast<double>(drive.camera_matrix[11U]);
            out.valid = true;
        }
        for (const auto &face : mesh->faces) {
            std::array<std::size_t, 4U> indices{};
            const std::size_t corners = face.corner_count;
            if (corners < 3U || corners > 4U) continue;
            bool valid = true;
            for (std::size_t k = 0; k < corners; ++k) {
                indices[k] = face.vertex_indices[k];
                if (indices[k] >= projected.size() || !projected[indices[k]].valid) {
                    valid = false;
                }
            }
            if (!valid) continue;
            const auto &a = projected[indices[0U]].world;
            const auto &b = projected[indices[1U]].world;
            const auto &c = projected[indices[2U]].world;
            const std::array<double, 3U> e1{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
            const std::array<double, 3U> e2{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
            std::array<double, 3U> normal{e1[1] * e2[2] - e1[2] * e2[1],
                                          e1[2] * e2[0] - e1[0] * e2[2],
                                          e1[0] * e2[1] - e1[1] * e2[0]};
            const double length =
                std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            if (length <= 1e-9) continue;
            normal[0] /= length;
            normal[1] /= length;
            normal[2] /= length;
            const double diffuse =
                std::abs(normal[0] * light[0] + normal[1] * light[1] + normal[2] * light[2]);
            const double shade = 0.55 + 0.45 * diffuse;
            const auto color = pack_rgb565(static_cast<unsigned>(face.red * shade),
                                           static_cast<unsigned>(face.green * shade),
                                           static_cast<unsigned>(face.blue * shade));
            double depth = 0.0;
            for (std::size_t k = 0; k < corners; ++k) {
                depth += projected[indices[k]].depth;
            }
            depth /= static_cast<double>(corners);
            const auto add_triangle = [&](std::size_t i0, std::size_t i1, std::size_t i2) {
                MeshTriangle tri;
                tri.screen = {projected[indices[i0]].x, projected[indices[i0]].y,
                              projected[indices[i1]].x, projected[indices[i1]].y,
                              projected[indices[i2]].x, projected[indices[i2]].y};
                tri.depth = depth;
                tri.color = color;
                triangles.push_back(tri);
            };
            add_triangle(0U, 1U, 2U);
            if (corners == 4U) {
                add_triangle(0U, 2U, 3U);
            }
        }
    }
    std::sort(triangles.begin(), triangles.end(),
              [depth_sign](const MeshTriangle &lhs, const MeshTriangle &rhs) {
                  return depth_sign >= 0.0 ? lhs.depth > rhs.depth : lhs.depth < rhs.depth;
              });
    {
        static bool logged_triangles = false;
        if (!logged_triangles) {
            logged_triangles = true;
            std::cout << "destruction_mesh_triangles=" << triangles.size()
                      << " explosion_age=" << hud.explosion_age << '\n';
        }
    }
    const auto fill_triangle = [&](const MeshTriangle &tri) {
        const auto &s = tri.screen;
        const double min_x = std::min({s[0], s[2], s[4]});
        const double max_x = std::max({s[0], s[2], s[4]});
        const double min_y = std::min({s[1], s[3], s[5]});
        const double max_y = std::max({s[1], s[3], s[5]});
        const auto x0 = static_cast<int>(std::floor(min_x));
        const auto x1 = static_cast<int>(std::ceil(max_x));
        const auto y0 = static_cast<int>(std::floor(min_y));
        const auto y1 = static_cast<int>(std::ceil(max_y));
        if (x1 < 0 || y1 < 0 || x0 >= static_cast<int>(viewer.course.raster.width) ||
            y0 >= static_cast<int>(viewer.course.raster.height)) {
            return;
        }
        const int xs = std::max(0, x0);
        const int xe = std::min(static_cast<int>(viewer.course.raster.width) - 1, x1);
        const int ys = std::max(0, y0);
        const int ye = std::min(static_cast<int>(viewer.course.raster.height) - 1, y1);
        for (int y = ys; y <= ye; ++y) {
            const double scan = y + 0.5;
            std::array<double, 3U> hits{};
            std::size_t hit_count = 0U;
            const auto edge = [&](double ax, double ay, double bx, double by) {
                if ((ay <= scan && by > scan) || (by <= scan && ay > scan)) {
                    const double t = (scan - ay) / (by - ay);
                    if (hit_count < hits.size()) {
                        hits[hit_count++] = ax + t * (bx - ax);
                    }
                }
            };
            edge(s[0], s[1], s[2], s[3]);
            edge(s[2], s[3], s[4], s[5]);
            edge(s[4], s[5], s[0], s[1]);
            if (hit_count < 2U) continue;
            if (hits[1] < hits[0]) std::swap(hits[0], hits[1]);
            const int start = std::max(xs, static_cast<int>(std::ceil(hits[0] - 0.5)));
            const int end = std::min(xe, static_cast<int>(std::floor(hits[1] - 0.5)));
            for (int x = start; x <= end; ++x) {
                composited_raster_pixels[static_cast<std::size_t>(y) * viewer.course.raster.width +
                                         static_cast<std::size_t>(x)] = tri.color;
            }
        }
    };
    for (const auto &tri : triangles) {
        fill_triangle(tri);
    }
    // The original flame is the DAT 357 fire sprite, drawn after
    // all destruction modes (type-1 fireball block below), so the
    // fitted flame is only the fallback for a missing bank.
    if (!art.fire_sprite_bank) {
        const auto here = render::project_original_race_world_point(
            {static_cast<float>(active_state.pos_x), static_cast<float>(active_state.pos_y),
             static_cast<float>(active_state.pos_z)},
            drive.camera_matrix, offsets);
        const auto ahead = render::project_original_race_world_point(
            {static_cast<float>(active_state.pos_x + active_state.forward_x),
             static_cast<float>(active_state.pos_y + active_state.forward_y),
             static_cast<float>(active_state.pos_z)},
            drive.camera_matrix, offsets);
        if (here && ahead) {
            const double cx = static_cast<double>((*here)[0]) - viewer.course.camera[0];
            const double cy = static_cast<double>((*here)[1]) - viewer.course.camera[1] - 8.0;
            const double yaw_screen = std::atan2(static_cast<double>((*ahead)[1] - (*here)[1]),
                                                 static_cast<double>((*ahead)[0] - (*here)[0]));
            render::draw_explosion(composited_raster_pixels, viewer.course.raster.width,
                                   viewer.course.raster.height, cx, cy, yaw_screen,
                                   hud.explosion_age);
        }
    }
    // Object 10: the 16-vertex fireball sphere. Use its
    // projected extent to size a soft fire gradient; the
    // exact per-face gradient is computed by the original
    // renderer from the record age/type.
    double fireball_scale = 0.0014;
    if (const char *fb_env = std::getenv("MCR_DESTRUCTION_FIREBALL_SCALE")) {
        fireball_scale = std::atof(fb_env);
    }
    double fireball_lift = 0.35;
    if (const char *lift_env = std::getenv("MCR_DESTRUCTION_FIREBALL_LIFT")) {
        fireball_lift = std::atof(lift_env);
    }
    const bool draw_fireball = std::getenv("MCR_DESTRUCTION_FIREBALL") != nullptr;
    for (const auto &p : destruction.texture_particles) {
        if (!draw_fireball || !p.active || p.type != 10) {
            continue;
        }
        const double yaw = p.angle;
        const double pitch = p.spin * 8.0;
        const double roll = p.spin * 4.0;
        const double cy = std::cos(yaw);
        const double sy = std::sin(yaw);
        const double cp = std::cos(pitch);
        const double sp = std::sin(pitch);
        const double cr = std::cos(roll);
        const double sr = std::sin(roll);
        const auto center_projected = render::project_original_race_world_point(
            {static_cast<float>(p.x), static_cast<float>(p.y),
             static_cast<float>(p.z + fireball_lift)},
            drive.camera_matrix, offsets);
        if (!center_projected) continue;
        const double ccx = static_cast<double>((*center_projected)[0]) - viewer.course.camera[0];
        const double ccy =
            static_cast<double>((*center_projected)[1]) - viewer.course.camera[1] - 8.0;
        const double age_scale = 0.55 + std::min(60, std::max(0, p.age)) / 60.0 * 0.65;
        double radius = 0.0;
        for (const auto &v : destruction_sphere_vertices) {
            const double lx = static_cast<double>(v[0]) * fireball_scale * age_scale;
            const double ly = static_cast<double>(v[1]) * fireball_scale * age_scale;
            const double lz = static_cast<double>(v[2]) * fireball_scale * age_scale;
            const double x1 = lx * cy - ly * sy;
            const double y1 = lx * sy + ly * cy;
            const double z1 = lz;
            const double y2 = y1 * cp - z1 * sp;
            const double z2 = y1 * sp + z1 * cp;
            const double x3 = x1 * cr + z2 * sr;
            const double z3 = -x1 * sr + z2 * cr;
            const auto vp = render::project_original_race_world_point(
                {p.x + x3, p.y + y2, p.z + z3 + fireball_lift}, drive.camera_matrix, offsets);
            if (!vp) continue;
            const double vx = static_cast<double>((*vp)[0]) - viewer.course.camera[0];
            const double vy = static_cast<double>((*vp)[1]) - viewer.course.camera[1] - 8.0;
            radius = std::max(radius, std::hypot(vx - ccx, vy - ccy));
        }
        if (radius < 1.0) continue;
        const double core[3] = {255.0, 150.0, 20.0};
        const double edge[3] = {180.0, 30.0, 0.0};
        render::detail::blob(
            composited_raster_pixels, viewer.course.raster.width, viewer.course.raster.height, ccx,
            ccy, radius * 1.05, radius, yaw, 0.92, core, edge,
            static_cast<std::uint32_t>(p.type * 131U) + static_cast<std::uint32_t>(p.age), 0.35);
        const double inner_core[3] = {255.0, 245.0, 180.0};
        const double inner_edge[3] = {255.0, 140.0, 10.0};
        render::detail::blob(
            composited_raster_pixels, viewer.course.raster.width, viewer.course.raster.height, ccx,
            ccy - radius * 0.08, radius * 0.55, radius * 0.55, yaw * 1.3, 0.9, inner_core,
            inner_edge,
            static_cast<std::uint32_t>(p.type * 197U) + static_cast<std::uint32_t>(p.age), 0.4);
    }
}

void RaceCompositor::draw_object_experiment(std::array<float, 2U> offsets) {
    int atlas_row = 16;
    if (const char *row_env = std::getenv("MCR_DESTRUCTION_OBJECT_ROW")) {
        atlas_row = std::atoi(row_env);
    }
    atlas_row = std::clamp(atlas_row, 0, 127);
    double object_scale = 1.5;
    if (const char *scale_env = std::getenv("MCR_DESTRUCTION_OBJECT_SCALE")) {
        object_scale = std::atof(scale_env);
    }
    double object_alpha = 0.85;
    if (const char *alpha_env = std::getenv("MCR_DESTRUCTION_OBJECT_ALPHA")) {
        object_alpha = std::atof(alpha_env);
    }
    for (const auto &p : destruction.texture_particles) {
        if (!p.active || p.type < 5 || p.type > 13) continue;
        const auto &tex = destruction.object_textures[static_cast<std::size_t>(p.type)];
        if (tex.pixels.empty() || tex.width <= 0 || tex.height <= 0) {
            continue;
        }
        const auto projected = render::project_original_race_world_point(
            {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)},
            drive.camera_matrix, offsets);
        if (!projected) continue;
        const std::int64_t cx = static_cast<std::int64_t>(static_cast<double>((*projected)[0]) -
                                                          viewer.course.camera[0]);
        const std::int64_t cy = static_cast<std::int64_t>(static_cast<double>((*projected)[1]) -
                                                          viewer.course.camera[1]) -
                                8;
        const double half_w = std::max(1.0, tex.width * object_scale * 0.5);
        const double half_h = std::max(1.0, tex.height * object_scale * 0.5);
        const int iw = static_cast<int>(half_w);
        const int ih = static_cast<int>(half_h);
        const double c = std::cos(p.angle);
        const double s = std::sin(p.angle);
        for (int dy = -ih; dy <= ih; ++dy) {
            for (int dx = -iw; dx <= iw; ++dx) {
                const double rx = dx * c + dy * s;
                const double ry = -dx * s + dy * c;
                const int tx = static_cast<int>((rx / (2.0 * half_w) + 0.5) * tex.width);
                const int ty = static_cast<int>((ry / (2.0 * half_h) + 0.5) * tex.height);
                if (tx < 0 || ty < 0 || tx >= tex.width || ty >= tex.height) {
                    continue;
                }
                const unsigned m = tex.pixels[static_cast<std::size_t>(ty) * tex.width + tx];
                if (m == 0U) continue;
                const std::uint16_t color =
                    destruction.object_atlas[static_cast<std::size_t>(atlas_row) * 256U + m];
                const unsigned sr = (color >> 11) & 31U;
                const unsigned sg = (color >> 5) & 63U;
                const unsigned sb = color & 31U;
                if (sr + sg + sb < 4U) continue;
                const std::int64_t px = cx + dx;
                const std::int64_t py = cy + dy;
                if (px < 0 || py < 0 ||
                    px >= static_cast<std::int64_t>(viewer.course.raster.width) ||
                    py >= static_cast<std::int64_t>(viewer.course.raster.height)) {
                    continue;
                }
                auto &dst = composited_raster_pixels[static_cast<std::size_t>(py) *
                                                         viewer.course.raster.width +
                                                     static_cast<std::size_t>(px)];
                const unsigned dr = (dst >> 11) & 31U;
                const unsigned dg = (dst >> 5) & 63U;
                const unsigned db = dst & 31U;
                const double alpha = object_alpha;
                const unsigned nr = static_cast<unsigned>(dr * (1.0 - alpha) + sr * alpha);
                const unsigned ng = static_cast<unsigned>(dg * (1.0 - alpha) + sg * alpha);
                const unsigned nb = static_cast<unsigned>(db * (1.0 - alpha) + sb * alpha);
                dst = static_cast<std::uint16_t>((nr << 11) | (ng << 5) | nb);
            }
        }
    }
}

void RaceCompositor::draw_texture_experiment(std::array<float, 2U> offsets) {
    const auto &frames = destruction.particle_textures->frames;
    for (const auto &p : destruction.texture_particles) {
        if (!p.active) continue;
        const auto projected = render::project_original_race_world_point(
            {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)},
            drive.camera_matrix, offsets);
        if (!projected) continue;
        const std::int64_t cx = static_cast<std::int64_t>(static_cast<double>((*projected)[0]) -
                                                          viewer.course.camera[0]);
        const std::int64_t cy = static_cast<std::int64_t>(static_cast<double>((*projected)[1]) -
                                                          viewer.course.camera[1]) -
                                8;
        // DAT 138 phase mapping recovered from the
        // 13-frame bank: 4 = red flash, 7 = orange flame,
        // 3 = tan dust, 1 = gray smoke.
        std::size_t frame_index = 1U;
        double scale = 8.0;
        double alpha = std::max(0.2, 0.8 - (p.age - 50) * 0.006);
        if (p.age < 8) {
            frame_index = 4U;
            scale = 5.0 + p.age * 0.12;
            alpha = 0.95;
        } else if (p.age < 24) {
            frame_index = 7U;
            scale = 6.0 + (p.age - 8) * 0.06;
            alpha = 0.9;
        } else if (p.age < 50) {
            frame_index = 3U;
            scale = 7.0 + (p.age - 24) * 0.04;
            alpha = 0.82;
        }
        if (frame_index >= frames.size()) continue;
        const auto &tex = frames[frame_index];
        if (tex.pixels.empty() || tex.width == 0U || tex.height == 0U) {
            continue;
        }
        const int half = std::max(1, static_cast<int>(8.0 * scale));
        const double c = std::cos(p.angle);
        const double s = std::sin(p.angle);
        for (int dy = -half; dy <= half; ++dy) {
            for (int dx = -half; dx <= half; ++dx) {
                const double rx = dx * c + dy * s;
                const double ry = -dx * s + dy * c;
                const int tx = static_cast<int>((rx / (2.0 * half) + 0.5) * tex.width);
                const int ty = static_cast<int>((ry / (2.0 * half) + 0.5) * tex.height);
                if (tx < 0 || ty < 0 || tx >= static_cast<int>(tex.width) ||
                    ty >= static_cast<int>(tex.height)) {
                    continue;
                }
                const std::uint16_t v = tex.pixels[static_cast<std::size_t>(ty) * tex.width +
                                                   static_cast<std::size_t>(tx)];
                const unsigned r5 = (v >> 11) & 31U;
                const unsigned g6 = (v >> 5) & 63U;
                const unsigned b5 = v & 31U;
                if (r5 + g6 + b5 < 4U) continue;
                const std::int64_t px = cx + dx;
                const std::int64_t py = cy + dy;
                if (px < 0 || py < 0 ||
                    px >= static_cast<std::int64_t>(viewer.course.raster.width) ||
                    py >= static_cast<std::int64_t>(viewer.course.raster.height)) {
                    continue;
                }
                auto &dst = composited_raster_pixels[static_cast<std::size_t>(py) *
                                                         viewer.course.raster.width +
                                                     static_cast<std::size_t>(px)];
                const unsigned dr = (dst >> 11) & 31U;
                const unsigned dg = (dst >> 5) & 63U;
                const unsigned db = dst & 31U;
                const unsigned nr = static_cast<unsigned>(dr * (1.0 - alpha) + r5 * alpha);
                const unsigned ng = static_cast<unsigned>(dg * (1.0 - alpha) + g6 * alpha);
                const unsigned nb = static_cast<unsigned>(db * (1.0 - alpha) + b5 * alpha);
                dst = static_cast<std::uint16_t>((nr << 11) | (ng << 5) | nb);
            }
        }
    }
}

} // namespace mcr::app::race

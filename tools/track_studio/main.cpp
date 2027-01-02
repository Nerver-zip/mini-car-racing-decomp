// The track studio: makes the courses of the experimental league.
//
//   track_studio list
//   track_studio preview TRACK OUT.ppm [SCALE SAMPLES]   a quick look at a whole map
//   track_studio plan TRACK OUT.ppm                      roads, walls and lines from above
//   track_studio crop TRACK OUT.ppm U V [SAMPLES W H]    a part at the size of the game
//   track_studio build TRACK DIR [SAMPLES]               course, menu picture and report
//   track_studio drive TRACK DATFILE DIR [CAR ROUGH]     drives it with every car, headless
//   track_studio check DATFILE DIR                       the same for all, after a build
//   track_studio overpasses COURSE...                    whether cars show through roads
//   track_studio large TRACK DIR TO [SAMPLES]            the ground at twice the size, after a build
//   track_studio package DIR ASSETS/VERSION LICENSE      the asset package from all of DIR
//   track_studio package-hd DIR ASSETS/VERSION LICENSE   the same from the results of `large`
//   track_studio catalogue                               what docs/EXPERIMENTAL-LEAGUE.md lists
//
// TRACK is a number or the short name from `list`.
#include "catalogue.hpp"
#include "check.hpp"
#include "drive.hpp"
#include "large.hpp"

#include "mcr/core/sha256.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/hd/lighting.hpp"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace studio {
namespace {

const Entry &find(const std::string &name) {
    for (const auto &e : catalogue())
        if (e.id == name || (!name.empty() && std::isdigit(static_cast<unsigned char>(name[0])) &&
                             std::atoi(name.c_str()) == e.number))
            return e;
    throw std::runtime_error("no track " + name);
}

struct Ready {
    Work work;
    Camera camera;
    Coverage coverage;
    P2 low, high; // of the roads, in pixels
};

void make(const Entry &entry, Ready &r, bool dressed = true) {
    r.work.random = Random(static_cast<std::uint32_t>(entry.number) * 7919U);
    entry.layout(r.work);
    r.work.track.build();
    if (entry.prepare) entry.prepare(r.work);
    const Track &track = r.work.track;
    r.low = {1e9F, 1e9F}, r.high = {-1e9F, -1e9F};
    std::vector<P2> seen;
    for (const auto &f : track.faces) {
        V sum{};
        for (const int v : f.v) sum += track.vertices[static_cast<std::size_t>(v)];
        for (const int v : f.v)
            seen.push_back(r.camera.pixel(track.vertices[static_cast<std::size_t>(v)]));
        seen.push_back(r.camera.pixel(sum / 3));
    }
    for (const P2 p : seen)
        r.low = {std::min(r.low.x, p.x), std::min(r.low.y, p.y)},
        r.high = {std::max(r.high.x, p.x), std::max(r.high.y, p.y)};
    const P2 margin{r.work.margin_x, r.work.margin_y};
    // Whole pixels, so that pictures and drawn cars agree.
    const P2 shift{std::ceil(256 + margin.x - r.low.x), std::ceil(256 + margin.y - r.low.y)};
    r.camera.origin = shift;
    r.low = r.low + shift, r.high = r.high + shift;
    r.coverage.width = static_cast<int>((r.high.x + margin.x) / 16) + 1,
    r.coverage.height = static_cast<int>((r.high.y + margin.y) / 16) + 1;
    r.coverage.on.assign(static_cast<std::size_t>(r.coverage.width) *
                             static_cast<std::size_t>(r.coverage.height),
                         0);
    for (P2 p : seen) {
        p = p + shift;
        for (int y = static_cast<int>((p.y - margin.y) / 16);
             y <= static_cast<int>((p.y + margin.y) / 16); ++y)
            for (int x = static_cast<int>((p.x - margin.x) / 16);
                 x <= static_cast<int>((p.x + margin.x) / 16); ++x)
                if (x >= 0 && y >= 0 && x < r.coverage.width && y < r.coverage.height)
                    r.coverage.on[static_cast<std::size_t>(y) *
                                      static_cast<std::size_t>(r.coverage.width) +
                                  static_cast<std::size_t>(x)] = 1;
    }
    // Close small holes: a tile costs less than a black corner.
    for (int y = 0; y < r.coverage.height; ++y)
        for (int x = 0, last = -1; x < r.coverage.width; ++x) {
            auto *row = r.coverage.on.data() + static_cast<std::ptrdiff_t>(y) * r.coverage.width;
            if (!row[x]) continue;
            if (last >= 0 && x - last < 50) std::fill(row + last, row + x, std::uint8_t{1});
            last = x;
        }
    if (dressed) entry.dress(r.work);
}

Tracer trace(const Scene &scene) {
    Tracer tracer(scene.mesh);
    std::vector<std::uint8_t> special(scene.mesh.triangles.size());
    for (std::size_t i = 0; i < special.size(); ++i) {
        const auto &m = scene.materials.at(scene.mesh.triangles[i].material);
        special[i] = m.glass || m.ghost || m.hole || m.thin;
    }
    tracer.set_special(std::move(special));
    return tracer;
}

// The whole map in a picture of the given size.
struct Map {
    Camera camera;
    float scale{};
};
Map map_of(const Ready &r, int width, int height) {
    const P2 size = r.high - r.low;
    Map map{r.camera, std::min(static_cast<float>(width) / (size.x + 260),
                               static_cast<float>(height) / (size.y + 200))};
    const P2 middle = (r.low + r.high) * .5F;
    map.camera.origin = map.camera.origin - middle +
                        P2{static_cast<float>(width) / map.scale / 2,
                           static_cast<float>(height) / map.scale / 2 - 20};
    return map;
}
Rgb8 overview(const Ready &r, const Tracer &tracer, int width, int height, int samples) {
    const auto [camera, scale] = map_of(r, width, height);
    RenderSettings settings;
    settings.samples = samples, settings.scale = scale;
    const auto picture = render(r.work.scene, tracer, camera, width, height, settings);
    return develop(r.work.scene, picture, scale);
}

Rgb8 plan(const Ready &r) {
    const float scale = 26.F;
    const int size = static_cast<int>(2 * r.work.track.extent * scale);
    Rgb8 image{size, size,
               std::vector<std::uint8_t>(
                   static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 3, 24)};
    const auto dot_at = [&](P2 p, int red, int green, int blue, int width = 1) {
        const int x = static_cast<int>((p.x + r.work.track.extent) * scale),
                  y = size - 1 - static_cast<int>((p.y + r.work.track.extent) * scale);
        for (int dy = 0; dy < width; ++dy)
            for (int dx = 0; dx < width; ++dx) {
                if (x + dx < 0 || y + dy < 0 || x + dx >= size || y + dy >= size) continue;
                const auto i = (static_cast<std::size_t>(y + dy) * static_cast<std::size_t>(size) +
                                static_cast<std::size_t>(x + dx)) *
                               3;
                image.rgb[i] = static_cast<std::uint8_t>(red),
                image.rgb[i + 1] = static_cast<std::uint8_t>(green),
                image.rgb[i + 2] = static_cast<std::uint8_t>(blue);
            }
    };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const P2 p{(static_cast<float>(x) + .5F) / scale - r.work.track.extent,
                       (static_cast<float>(size - 1 - y) + .5F) / scale - r.work.track.extent};
            const auto floors = r.work.track.floors(p);
            if (floors.empty()) continue;
            const auto &f = floors.back();
            const int shade = std::clamp(90 + static_cast<int>(f.z * 80), 40, 230),
                      flags = r.work.track.faces[static_cast<std::size_t>(f.face)].flags;
            dot_at(p, f.level ? shade : shade / 2 + 30, flags ? shade * 3 / 4 : shade,
                   floors.size() > 1 ? 230 : shade / 2 + 40);
        }
    const auto line = [&](V a, V b, int red, int green, int blue, int width) {
        const int steps = static_cast<int>(length(b - a) * scale) + 1;
        for (int i = 0; i <= steps; ++i)
            dot_at(flat(mix(a, b, static_cast<float>(i) / static_cast<float>(steps))), red, green,
                   blue, width);
    };
    for (const auto &w : r.work.track.walls)
        for (std::size_t i = 0; i + (w.closed ? 0 : 1) < w.points.size(); ++i)
            line(w.points[i], w.points[(i + 1) % w.points.size()], 255, 70, 50, 2);
    for (const auto &l : r.work.track.lines)
        line(l.a, l.b,
             l.kind == 2 ? 255
             : l.kind    ? 255
                         : 90,
             l.kind == 2 ? 255
             : l.kind    ? 200
                         : 90,
             l.kind == 2 ? 255
             : l.kind    ? 0
                         : 120,
             l.kind ? 2 : 1);
    for (const auto &rec : r.work.track.records) dot_at(flat(rec.p), 60, 255, 120, 4);
    dot_at(flat(r.work.track.grid[0]), 255, 0, 255, 5);
    return image;
}

template <typename T> void save(const std::filesystem::path &path, const std::vector<T> &bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size() * sizeof(T)));
    if (!file) throw std::runtime_error("cannot write " + path.string());
}

// Little-endian RGB565 with an ordered pattern, which hides the steps.
std::vector<std::uint8_t> packed(const Rgb8 &image) {
    constexpr std::array<int, 16> pattern{0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    std::vector<std::uint8_t> bytes;
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x) {
            const auto *c =
                &image.rgb[(static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                            static_cast<std::size_t>(x)) *
                           3];
            const auto step = [&](int value, int top) {
                return std::min(
                    top, (value * top * 32 +
                          (2 * pattern[static_cast<std::size_t>(y % 4 * 4 + x % 4)] + 1) * 255) /
                             (255 * 32));
            };
            const int v = step(c[0], 31) << 11 | step(c[1], 63) << 5 | step(c[2], 31);
            bytes.push_back(static_cast<std::uint8_t>(v & 255)),
                bytes.push_back(static_cast<std::uint8_t>(v >> 8));
        }
    return bytes;
}

// What the menu knows about a track, as JSON.
std::string describe(const Entry &e, const Ready &r) {
    constexpr std::array<const char *, 5> grades{"Easy", "Medium", "Demanding", "Hard", "Expert"};
    const Track &t = r.work.track;
    const auto [camera, scale] = map_of(r, 1024, 512);
    std::string text = "{\"id\": \"" + e.id + "\", \"name\": \"" + e.name + "\", \"note\": \"" +
                       e.theme + " - " + grades.at(static_cast<std::size_t>(e.difficulty - 1)) +
                       "\", \"laps\": " + std::to_string(t.laps) + ", \"about\": [";
    std::string line, word; // lines that fit the plate of the menu
    bool first = true;
    const auto flush = [&] {
        if (!line.empty())
            text += (first ? "\"" : ", \"") + line + "\"", first = false, line.clear();
    };
    for (const char c : e.concept_ + " ") {
        if (c != ' ') {
            word += c;
            continue;
        }
        if (line.size() + word.size() + 1 > 40) flush();
        line += (line.empty() ? "" : " ") + word, word.clear();
    }
    flush();
    text += "], \"route\": [";
    const Road &way = t.route();
    const float end = t.finish >= 0 ? t.finish : t.loops() ? t.start + t.lap() : way.to;
    for (int i = 0; i < 400; ++i) {
        const P2 p = camera.pixel(
            way.path.at(t.onto(t.start + (end - t.start) * static_cast<float>(i) / 399)).p);
        char point[48];
        std::snprintf(point, sizeof point, "%s[%.4f, %.4f]", i ? ", " : "",
                      static_cast<double>(p.x * scale / 1024),
                      static_cast<double>(p.y * scale / 512));
        text += point;
    }
    text += "]";
    for (std::size_t i = 0; i < t.seams.size(); ++i) {
        const auto &seam = t.seams[i];
        char numbers[160];
        std::snprintf(numbers, sizeof numbers, "%s[%.6f, %.6f, %.6f, %.6f, %.6f, %.6f, %.6f, %.6f]",
                      i ? ", " : ", \"seams\": [", static_cast<double>(seam.a.x),
                      static_cast<double>(seam.a.y), static_cast<double>(seam.b.x),
                      static_cast<double>(seam.b.y), static_cast<double>(seam.z),
                      static_cast<double>(seam.move.x), static_cast<double>(seam.move.y),
                      static_cast<double>(seam.move.z));
        text += numbers;
    }
    return text + (t.seams.empty() ? "}" : "]}");
}

// Pictures use every processor and much memory, so only one is made at a time.
class Turn {
  public:
#ifdef _WIN32
    explicit Turn(const std::filesystem::path &) {}
#else
    explicit Turn(const std::filesystem::path &dir)
        : file_(open((dir / "lock").c_str(), O_CREAT | O_RDWR, 0644)) {
        if (file_ >= 0) (void)flock(file_, LOCK_EX);
    }
    ~Turn() {
        if (file_ >= 0) close(file_);
    }
    Turn(const Turn &) = delete;
    Turn &operator=(const Turn &) = delete;

  private:
    int file_;
#endif
};

// Puts the shape behind poles and wires into the surfaces of the picture. They keep their
// own colour, so that a pole in the light does not vanish.
void look_behind_thin(const Ready &r, const Tracer &tracer, Picture &raw) {
    const auto &materials = r.work.scene.materials;
    if (std::none_of(materials.begin(), materials.end(), [](const auto &m) { return m.thin; }))
        return;
    parallel(raw.height, [&](int y) {
        for (int x = 0; x < raw.width; ++x) {
            const auto i = raw.at(x, y);
            if (raw.depth[i] >= 1e8F) continue;
            // `material` is that of one ray, so the edge of a pole shows only beside it.
            bool thin = false;
            for (int ny = std::max(0, y - 1); ny <= std::min(raw.height - 1, y + 1); ++ny)
                for (int nx = std::max(0, x - 1); nx <= std::min(raw.width - 1, x + 1); ++nx)
                    thin = thin || (raw.depth[raw.at(nx, ny)] < 1e8F &&
                                    materials[raw.material[raw.at(nx, ny)]].thin);
            if (!thin) continue;
            const auto s = behind_thin(
                r.work.scene, tracer,
                r.camera.ray({static_cast<float>(x) + .5F, static_cast<float>(y) + .5F}));
            if (s.depth >= 1e8F) continue;
            raw.place[i] = s.place, raw.normal[i] = s.normal, raw.depth[i] = s.depth;
        }
    });
}

// Export a 1/2-resolution 3D surface G-buffer (octahedral normal, 16-bit Z, sRGB albedo, spec)
// and a .lighting.json sidecar from a Track Studio night scene with zero extra ray tracing.
void export_dynamic_lighting(const Entry &entry, const Ready &r, const Picture &raw,
                             const std::filesystem::path &stem) {
    const auto &dl = r.work.scene.dynamic_lighting;
    if (!dl.enabled) return;

    constexpr int step = 2;
    const int gw = (raw.width + step - 1) / step;
    const int gh = (raw.height + step - 1) / step;
    float z_min = 1e9F, z_max = -1e9F;
    for (std::size_t i = 0; i < raw.depth.size(); ++i) {
        if (raw.depth[i] >= 1e8F) continue;
        z_min = std::min(z_min, raw.place[i].z);
        z_max = std::max(z_max, raw.place[i].z);
    }
    if (z_max <= z_min) z_min = -1.5F, z_max = 3.0F;
    z_min -= 0.25F, z_max += 0.25F;

    mcr::hd::SurfaceGbuf gbuf;
    gbuf.origin_x = 0;
    gbuf.origin_y = 0;
    gbuf.map_width = raw.width;
    gbuf.map_height = raw.height;
    gbuf.width = gw;
    gbuf.height = gh;
    gbuf.z_min = z_min;
    gbuf.z_max = z_max;
    const std::size_t pixels = static_cast<std::size_t>(gw) * static_cast<std::size_t>(gh);
    gbuf.geom_rgba.resize(pixels * 4U);
    gbuf.albedo_rgba.resize(pixels * 4U);

    parallel(gh, [&](int gy) {
        for (int gx = 0; gx < gw; ++gx) {
            V n_sum{}, alb_sum{};
            float spec_sum = 0.F, best_depth = 1e9F, best_z = z_min;
            int valid = 0;
            for (int dy = 0; dy < step; ++dy) {
                for (int dx = 0; dx < step; ++dx) {
                    const int sx = std::min(raw.width - 1, gx * step + dx);
                    const int sy = std::min(raw.height - 1, gy * step + dy);
                    const auto si = raw.at(sx, sy);
                    if (raw.depth[si] >= 1e8F) continue;
                    n_sum += raw.normal[si];
                    alb_sum += raw.albedo[si];
                    spec_sum += raw.spec[si];
                    if (raw.depth[si] < best_depth) {
                        best_depth = raw.depth[si];
                        best_z = raw.place[si].z;
                    }
                    ++valid;
                }
            }
            const std::size_t dst = static_cast<std::size_t>(gy) * static_cast<std::size_t>(gw) +
                                    static_cast<std::size_t>(gx);
            if (valid > 0) {
                const V n = unit(n_sum);
                const auto oct = mcr::hd::encode_octahedral({n.x, n.y, n.z});
                const float zn = clamp01((best_z - z_min) / (z_max - z_min));
                const auto q = static_cast<std::uint16_t>(std::lround(zn * 65535.0F));
                gbuf.geom_rgba[dst * 4U + 0U] = oct[0];
                gbuf.geom_rgba[dst * 4U + 1U] = oct[1];
                gbuf.geom_rgba[dst * 4U + 2U] = static_cast<std::uint8_t>(q >> 8U);
                gbuf.geom_rgba[dst * 4U + 3U] = static_cast<std::uint8_t>(q & 0xffU);
                const V alb = alb_sum / static_cast<float>(valid);
                const auto srgb = [](float c) -> std::uint8_t {
                    return static_cast<std::uint8_t>(
                        std::lround(std::pow(clamp01(c), 1.F / 2.2F) * 255.F));
                };
                gbuf.albedo_rgba[dst * 4U + 0U] = srgb(alb.x);
                gbuf.albedo_rgba[dst * 4U + 1U] = srgb(alb.y);
                gbuf.albedo_rgba[dst * 4U + 2U] = srgb(alb.z);
                gbuf.albedo_rgba[dst * 4U + 3U] = static_cast<std::uint8_t>(
                    std::lround(clamp01(spec_sum / static_cast<float>(valid)) * 255.F));
            } else {
                const auto oct = mcr::hd::encode_octahedral({0.0F, 0.0F, 1.0F});
                gbuf.geom_rgba[dst * 4U + 0U] = oct[0];
                gbuf.geom_rgba[dst * 4U + 1U] = oct[1];
                gbuf.geom_rgba[dst * 4U + 2U] = 0U;
                gbuf.geom_rgba[dst * 4U + 3U] = 0U;
                gbuf.albedo_rgba[dst * 4U + 0U] = 40U;
                gbuf.albedo_rgba[dst * 4U + 1U] = 42U;
                gbuf.albedo_rgba[dst * 4U + 2U] = 48U;
                gbuf.albedo_rgba[dst * 4U + 3U] = 24U;
            }
        }
    });
    const auto gbuf_bytes = mcr::hd::write_surface_gbuf(gbuf, 88);
    save(stem.string() + ".gbuf", gbuf_bytes);

    mcr::hd::TrackLighting tl;
    tl.enabled = true;
    tl.headlights = dl.headlights;
    tl.ambient = {dl.ambient.x, dl.ambient.y, dl.ambient.z};
    tl.shade_ambient = {dl.shade_ambient.x, dl.shade_ambient.y, dl.shade_ambient.z};
    tl.sky_light.direction = {r.work.scene.sky.sun.x, r.work.scene.sky.sun.y, r.work.scene.sky.sun.z};
    tl.sky_light.color = {dl.sky_color.x, dl.sky_color.y, dl.sky_color.z};
    tl.vehicle_exposure = dl.vehicle_exposure;
    tl.ground_dynamic_scale = dl.ground_dynamic_scale;
    tl.ground_exposure = dl.ground_exposure;
    tl.specular_strength = dl.specular_strength;
    tl.headlight_scale = dl.headlight_scale;
    tl.gbuffer = entry.id + ".gbuf";

    for (const auto &l : r.work.scene.lights) {
        const float peak = std::max({l.color.x, l.color.y, l.color.z});
        if (peak <= 1e-4F || l.reach <= 0.05F) continue;
        mcr::hd::EnvLight env;
        env.kind = l.cone > -1.F ? mcr::hd::LightKind::spot : mcr::hd::LightKind::point;
        env.position = {l.p.x, l.p.y, l.p.z};
        env.color = {l.color.x / peak, l.color.y / peak, l.color.z / peak};
        env.intensity = peak * dl.env_vehicle_scale;
        env.range = l.reach;
        if (env.kind == mcr::hd::LightKind::spot) {
            const V aim = unit(l.aim);
            env.direction = {aim.x, aim.y, aim.z};
            const float outer = std::acos(std::clamp(l.cone, -1.F, 1.F)) * 180.F / pi;
            env.outer_cone_deg = std::clamp(outer, 6.F, 175.F);
            env.inner_cone_deg = std::max(3.F, env.outer_cone_deg * 0.65F);
        }
        env.affects_ground = false; // already ray-traced into the baked ground map
        env.affects_vehicles = true;
        env.layer = -1;
        env.tag = "baked_env";
        tl.lights.push_back(std::move(env));
    }
    for (const auto &ex : dl.extra) {
        mcr::hd::EnvLight env;
        env.kind = ex.spot ? mcr::hd::LightKind::spot : mcr::hd::LightKind::point;
        env.position = {ex.position.x, ex.position.y, ex.position.z};
        env.color = {ex.color.x, ex.color.y, ex.color.z};
        env.intensity = ex.intensity;
        env.range = ex.range;
        env.direction = {ex.direction.x, ex.direction.y, ex.direction.z};
        env.inner_cone_deg = ex.inner_cone_deg;
        env.outer_cone_deg = ex.outer_cone_deg;
        env.affects_ground = ex.affects_ground;
        env.affects_vehicles = ex.affects_vehicles;
        env.layer = ex.layer;
        env.pulse_hz = ex.pulse_hz;
        env.pulse_depth = ex.pulse_depth;
        env.tag = ex.tag;
        tl.lights.push_back(std::move(env));
    }
    const auto json_text = mcr::hd::format_track_lighting(tl);
    save(stem.string() + ".lighting.json",
         std::vector<char>(json_text.begin(), json_text.end()));
    std::printf("%s: dynamic lighting exported (%zu lights, gbuf %dx%d %.1f MB)\n",
                entry.id.c_str(), tl.lights.size(), gw, gh,
                static_cast<double>(gbuf_bytes.size()) / 1e6);
}

void build(const Entry &entry, const std::filesystem::path &dir, int samples) {
    const auto start = std::chrono::steady_clock::now();
    const auto seconds = [&] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    };
    std::filesystem::create_directories(dir);
    const Turn turn(dir);
    Ready r;
    make(entry, r);
    const Tracer tracer = trace(r.work.scene);
    if (const auto found = obstacles(r.work.track, r.work.scene, tracer); !found.empty())
        throw std::runtime_error("something stands on the road: " + found.front());
    const int width = r.coverage.width * 16, height = r.coverage.height * 16;
    std::printf("%s: %zu triangles, %zu lights, picture %dx%d, %.1f s\n", entry.id.c_str(),
                r.work.scene.mesh.triangles.size(), r.work.scene.lights.size(), width, height,
                seconds());
    RenderSettings settings;
    settings.samples = samples;
    settings.wanted = [&](int x, int y) { return r.coverage.at(x, y); };
    auto raw = render(r.work.scene, tracer, r.camera, width, height, settings);
    const auto picture = develop(r.work.scene, raw);
    const auto cover = find_cover(r.work.scene, tracer, r.work.track, r.camera, r.coverage);
    const auto course = write_course({r.work.track, r.camera, r.coverage, picture, cover,
                                      r.work.lamps, r.work.shadow_color, r.work.detail});
    const auto stem = dir / entry.id;
    save(stem.string() + ".course", course);
    look_behind_thin(r, tracer, raw);
    export_dynamic_lighting(entry, r, raw, stem);
    const auto view = overview(r, tracer, 1024, 512, std::max(8, samples));
    write_ppm(stem.string() + ".ppm", view);
    save(stem.string() + ".rgb565", packed(view));
    const auto words = describe(entry, r);
    save(stem.string() + ".json", std::vector<char>(words.begin(), words.end()));
    const auto &t = r.work.track;
    std::printf("%s: %.1f MB, %zu vertices, %zu faces, %zu walls, %zu lines, %d checkpoints, route "
                "%.1f, %d unclear pixels, %.1f s\n",
                entry.id.c_str(), static_cast<double>(course.size()) / 1e6, t.vertices.size(),
                t.faces.size(), t.walls.size(), t.lines.size(), t.required,
                static_cast<double>(t.lines.front().left), cover.conflicts, seconds());
    check_course(course, picture, r.coverage);
}

std::string text_of(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(file), {}};
}

// The same scene and view once more, with four pixels for each one of the course.
void build_large(const Entry &entry, const std::filesystem::path &dir,
                 const std::filesystem::path &to, int samples) {
    const auto start = std::chrono::steady_clock::now();
    std::filesystem::create_directories(to);
    const Turn turn(dir);
    const auto text = text_of(dir / (entry.id + ".course"));
    Ready r;
    make(entry, r);
    const Tracer tracer = trace(r.work.scene);
    RenderSettings settings;
    settings.samples = samples, settings.scale = large_scale;
    settings.wanted = [&](int x, int y) {
        return r.coverage.at(x / large_scale, y / large_scale);
    };
    const int width = r.coverage.width * 16 * large_scale,
              height = r.coverage.height * 16 * large_scale;
    const auto file = to / (entry.id + ".art");
    write_large(file, std::as_bytes(std::span(text)),
                develop(r.work.scene,
                        render_strips(r.work.scene, tracer, r.camera, width, height, settings),
                        large_scale));
    std::printf("%s: %dx%d, %.1f MB, %.1f s\n", entry.id.c_str(), width, height,
                static_cast<double>(std::filesystem::file_size(file)) / 1e6,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
}

// Completes the package in `to`, whose name is its version, and leaves no file
// of these kinds from an earlier run.
void write_manifest(const std::filesystem::path &to, std::vector<std::filesystem::path> files,
                    const std::filesystem::path &license, const std::string &name,
                    const std::string &title, const std::vector<std::string> &kinds) {
    namespace fs = std::filesystem;
    fs::copy_file(license, to / "LICENSE.txt", fs::copy_options::overwrite_existing);
    files.emplace_back("LICENSE.txt");
    std::sort(files.begin(), files.end());
    std::vector<fs::path> old;
    for (const auto &entry : fs::directory_iterator(to))
        if (std::ranges::find(kinds, entry.path().extension().string()) != kinds.end() &&
            !std::ranges::binary_search(files, entry.path().filename()))
            old.push_back(entry.path());
    for (const auto &path : old) fs::remove(path);
    std::string manifest = "{\n  \"component\": \"assets\",\n  \"files\": [";
    for (std::size_t i = 0; i < files.size(); ++i) {
        const auto text = text_of(to / files[i]);
        const auto hash = mcr::sha256_hex(std::as_bytes(std::span(text)));
        manifest += std::string(i ? "," : "") + "\n    {\"path\": \"" + files[i].string() +
                    "\", \"sha256\": \"" + hash + "\", \"size\": " + std::to_string(text.size()) +
                    "}";
    }
    manifest += "\n  ],\n  \"format\": 1,\n  \"layout\": 1,\n  \"name\": \"" + name +
                "\",\n  \"title\": \"" + title + "\",\n  \"version\": \"" +
                to.filename().string() + "\"\n}\n";
    save(to / "manifest.json", std::vector<char>(manifest.begin(), manifest.end()));
}

void package_large(const std::filesystem::path &from, const std::filesystem::path &to,
                   const std::filesystem::path &license) {
    namespace fs = std::filesystem;
    fs::create_directories(to);
    std::vector<fs::path> files;
    for (const auto &track : catalogue()) {
        const auto name = track.id + ".art";
        fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing);
        files.emplace_back(name);
    }
    write_manifest(to, std::move(files), license, "experimental-league-hd",
                   std::string(league_name) + " in high definition", {".art"});
}

// The asset package that the game reads, from the results of `build`.
void package(const std::filesystem::path &from, const std::filesystem::path &to,
             const std::filesystem::path &license) {
    namespace fs = std::filesystem;
    fs::create_directories(to);
    // One list of all tracks. The game would also take several series.
    const std::string title = league_name;
    std::string league =
        "{\"name\": \"" + title + "\", \"series\": [\n {\"name\": \"" + title + "\", \"tracks\": [";
    std::vector<fs::path> files;
    const auto &tracks = catalogue();
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        league += (i ? ",\n  " : "\n  ") + text_of(from / (tracks[i].id + ".json"));
        for (const char *kind : {".course", ".rgb565"}) {
            const auto name = tracks[i].id + kind;
            fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing);
            files.emplace_back(name);
        }
        for (const char *opt_kind : {".lighting.json", ".gbuf"}) {
            const auto name = tracks[i].id + opt_kind;
            if (fs::is_regular_file(from / name)) {
                fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing);
                files.emplace_back(name);
            }
        }
    }
    league += "]}\n]}\n";
    save(to / "league.json", std::vector<char>(league.begin(), league.end()));
    files.emplace_back("league.json");
    write_manifest(to, std::move(files), license, "experimental-league", title,
                   {".course", ".rgb565", ".lighting.json", ".gbuf"});
}

// The built course, or without a build one that has a grey picture.
std::vector<std::byte> course_of(const Entry &entry, const Ready &r,
                                 const std::filesystem::path &dir) {
    if (const auto built = dir / (entry.id + ".course"); std::filesystem::exists(built)) {
        const auto text = text_of(built);
        const auto bytes = std::as_bytes(std::span(text));
        return {bytes.begin(), bytes.end()};
    }
    const auto width = static_cast<std::size_t>(r.coverage.width) * 16,
               height = static_cast<std::size_t>(r.coverage.height) * 16;
    const Rgb8 grey{static_cast<int>(width), static_cast<int>(height),
                    std::vector<std::uint8_t>(width * height * 3, 90)};
    Cover none;
    none.width = grey.width, none.height = grey.height, none.code.assign(width * height, 0);
    return write_course({r.work.track, r.camera, r.coverage, grey, none, r.work.lamps,
                         r.work.shadow_color, r.work.detail});
}
// Whether every car finished, also after driving wildly, and could be seen.
bool drive(const Entry &entry, const std::filesystem::path &data, const std::filesystem::path &dir,
           int car, bool wild) {
    Ready r;
    make(entry, r, false);
    const auto report = drive_course(entry.id, r.work.track, course_of(entry, r, dir),
                                     {data, dir / "keys", car, wild});
    save(dir / (entry.id + ".drive.json"), std::vector<char>(report.begin(), report.end()));
    return report.find("\"finished\": false") == std::string::npos &&
           report.find("\"unseen\": true") == std::string::npos &&
           report.find("\"bumpy\": true") == std::string::npos &&
           report.find("\"wild_recovered\": 0") == std::string::npos &&
           report.find("\"wild_recovered\": 1") == std::string::npos;
}

// Whether cars below a road are hidden and those on it are not.
bool layers_of(const std::filesystem::path &file) {
    const auto text = text_of(file);
    const auto course = std::as_bytes(std::span(text));
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(course);
    const auto &payload = std::get<mcr::formats::AsphaltDuellCoursePayloadView>(decoded);
    const auto roads =
        overpasses(mcr::simulation::CourseCollisionWorld::from_course_payload(payload), course);
    std::printf("%s: shows at %d of %d places below, vanishes at %d of %d above%s\n",
                file.string().c_str(), roads.shown, roads.under, roads.lost, roads.over,
                roads.good() ? "" : "  WRONG");
    return roads.good();
}

} // namespace

int run(int argc, char **argv) {
    const std::string command = argc > 1 ? argv[1] : "";
    const auto number = [&](int i, float otherwise) {
        return argc > i ? std::strtof(argv[i], nullptr) : otherwise;
    };
    if (command == "list") {
        for (const auto &e : catalogue())
            std::printf("%2d %-20s %s\n", e.number, e.id.c_str(), e.name.c_str());
        return 0;
    }
    if (command == "catalogue") {
        std::string text;
        for (const auto &e : catalogue()) {
            Ready r;
            make(e, r, false);
            const Track &t = r.work.track;
            float low = 1e9F, high = -1e9F;
            for (const V &v : t.vertices) low = std::min(low, v.z), high = std::max(high, v.z);
            const float once = t.finish >= 0 ? t.finish - t.start : t.lap();
            char numbers[160];
            std::snprintf(numbers, sizeof numbers,
                          "\"number\": %d, \"difficulty\": %d, \"laps\": %d, \"length\": %.1f, "
                          "\"climb\": %.2f, \"ways\": %zu, \"checkpoints\": %d",
                          e.number, e.difficulty, t.laps, static_cast<double>(once),
                          static_cast<double>(high - low), t.branches.size() + 1, t.required);
            text += (text.empty() ? "[\n {" : ",\n {") + std::string(numbers) + ", \"id\": \"" +
                    e.id + "\", \"name\": \"" + e.name + "\", \"theme\": \"" + e.theme +
                    "\", \"concept\": \"" + e.concept_ + "\", \"features\": \"" + e.features +
                    "\"}";
        }
        std::puts((text + "\n]").c_str());
        return 0;
    }
    if (command == "package" && argc == 5) {
        package(argv[2], argv[3], argv[4]);
        return 0;
    }
    if (command == "package-hd" && argc == 5) {
        package_large(argv[2], argv[3], argv[4]);
        return 0;
    }
    if (command == "check" && argc >= 4) {
        std::vector<const Entry *> selected;
        if (argc == 4)
            for (const auto &e : catalogue()) selected.push_back(&e);
        else
            for (int i = 4; i < argc; ++i) selected.push_back(&find(argv[i]));
        int bad = 0;
        for (const auto *entry : selected) {
            const auto &e = *entry;
            const auto file = std::filesystem::path(argv[3]) / (e.id + ".course");
            const bool layers = !std::filesystem::exists(file) || layers_of(file);
            if (!drive(e, argv[2], argv[3], -1, true) || !layers)
                ++bad, std::printf("%s FAILED\n", e.id.c_str());
        }
        std::printf("%zu tracks, %d with problems\n", selected.size(), bad);
        return bad ? 1 : 0;
    }
    if (command == "overpasses") { // also for courses that this program did not build
        int bad = 0;
        for (int i = 2; i < argc; ++i) bad += !layers_of(argv[i]);
        return bad ? 1 : 0;
    }
    if (argc < (command == "obstacles" ? 3 : 4)) {
        std::cerr
            << "usage: track_studio list\n"
               "       track_studio preview TRACK OUT.ppm [SCALE SAMPLES]    the whole picture, "
               "small\n"
               "       track_studio crop TRACK OUT.ppm U V [SAMPLES]         a full-size view of "
               "one place\n"
               "       track_studio plan TRACK OUT.ppm                       roads, walls and "
               "lines\n"
               "       track_studio build TRACK DIR [SAMPLES]                course, preview and "
               "description\n"
               "       track_studio drive TRACK DATFILE DIR [CAR WILD]       drive it with one car "
               "or all\n"
               "       track_studio obstacles TRACK                          what stands on its "
               "roads\n"
               "       track_studio overpasses COURSE...                    whether cars show "
               "through a road above them\n"
               "       track_studio check DATFILE DIR [TRACK...]             drive tracks with "
               "all cars\n"
               "       track_studio package DIR ASSETS/VERSION LICENSE        the asset package\n"
               "       track_studio large TRACK DIR TO [SAMPLES]             the ground at twice "
               "the size\n"
               "       track_studio package-hd DIR ASSETS/VERSION LICENSE     its asset package\n";
        return 2;
    }
    const std::string wanted = argv[2];
    const Entry &entry = find(wanted);
    if (command == "build") {
        build(entry, argv[3], static_cast<int>(number(4, 16)));
        return 0;
    }
    if (command == "large" && argc > 4) {
        build_large(entry, argv[3], argv[4], static_cast<int>(number(5, 16)));
        return 0;
    }
    if (command == "drive") {
        const std::filesystem::path dir = argc > 4 ? argv[4] : ".";
        std::filesystem::create_directories(dir);
        return drive(entry, argv[3], dir, static_cast<int>(number(5, -1)), number(6, 1) > 0) ? 0
                                                                                             : 1;
    }
    Ready r;
    make(entry, r, command != "plan");
    if (command == "plan") {
        write_ppm(argv[3], plan(r));
        std::printf("route %.1f, %zu faces, %zu walls, %zu lines\n",
                    static_cast<double>(r.work.track.lines.front().left), r.work.track.faces.size(),
                    r.work.track.walls.size(), r.work.track.lines.size());
        for (const V p : r.work.track.stacks)
            std::printf("  three roads behind each other at u %.2f v %.2f z %.2f\n",
                        static_cast<double>(to_uv(flat(p)).x),
                        static_cast<double>(to_uv(flat(p)).y), static_cast<double>(p.z));
        // The sharpest crest and the steepest place, besides the jumps.
        for (const Road &road : r.work.track.roads) {
            float crest = 0, steep = 0, lean = 0;
            P2 crest_at, steep_at;
            for (float a = road.from + .1F; a < road.to - .1F; a += .05F) {
                const auto p = road.path.at(a);
                steep_at = std::abs(p.climb) > steep ? to_uv(flat(p.p)) : steep_at;
                steep = std::max(steep, std::abs(p.climb)), lean = std::max(lean, std::abs(p.bank));
                if (r.work.track.flight(road, a)) continue;
                const float bend_down =
                    (road.path.at(a - .1F).climb - road.path.at(a + .1F).climb) / .2F +
                    p.bend * p.bank;
                if (bend_down > crest) crest = bend_down, crest_at = to_uv(flat(p.p));
            }
            std::printf("  %s: crest %.2f at %.1f %.1f, slope %.2f at %.1f %.1f, lean %.2f\n",
                        road.name.c_str(), static_cast<double>(crest),
                        static_cast<double>(crest_at.x), static_cast<double>(crest_at.y),
                        static_cast<double>(steep), static_cast<double>(steep_at.x),
                        static_cast<double>(steep_at.y), static_cast<double>(lean));
            if (const auto near = closest_flyby(r.work.track, road); near.gap < .35F)
                std::printf("  %s: a car at speed %.1f flies %.2f from another road at %.1f %.1f\n",
                            road.name.c_str(), static_cast<double>(near.speed),
                            static_cast<double>(near.gap),
                            static_cast<double>(to_uv(flat(near.car)).x),
                            static_cast<double>(to_uv(flat(near.car)).y));
        }
        // A bend tighter than half the road folds its inner edge; a climbing
        // one becomes a ramp that throws the cars into the air.
        for (const Road &road : r.work.track.roads) {
            float worst = 1, place = 0;
            const auto tell = [&] {
                const P2 q = to_uv(flat(road.path.at(place).p));
                if (worst < .12F)
                    std::printf("  tight bend of %s at u %.2f v %.2f: %.2f left inside\n",
                                road.name.c_str(), static_cast<double>(q.x),
                                static_cast<double>(q.y), static_cast<double>(worst));
                worst = 1;
            };
            for (float a = road.from; a < road.to; a += .03F) {
                const auto at = road.path.at(a);
                const float inside = 1 / std::max(1e-3F, std::abs(at.bend)) - at.width / 2;
                if (inside < worst) worst = inside, place = a;
                if (a - place > .8F) tell();
            }
            tell();
        }
        return 0;
    }
    const Tracer tracer = trace(r.work.scene);
    if (command == "obstacles") {
        for (const auto &line : obstacles(r.work.track, r.work.scene, tracer))
            std::printf("%s: %s\n", argv[2], line.c_str());
        for (const auto &line : hidden_stretches(r.work.track, r.work.scene, tracer))
            std::printf("%s: %s\n", argv[2], line.c_str());
        return 0;
    }
    if (command == "crop") { // preview at full size around a place given in u and v
        const V p = r.camera.on_ground(r.camera.pixel(lift(uv(number(4, 0), number(5, 0)))));
        Camera camera = r.camera;
        const int width = static_cast<int>(number(7, 1280)),
                  height = static_cast<int>(number(8, 920));
        camera.origin = camera.origin - camera.pixel(p) +
                        P2{static_cast<float>(width) / 2, static_cast<float>(height) / 2};
        RenderSettings settings;
        settings.samples = static_cast<int>(number(6, 8));
        write_ppm(argv[3], develop(r.work.scene,
                                   render(r.work.scene, tracer, camera, width, height, settings)));
        return 0;
    }
    if (command == "preview") {
        const float scale = number(4, .25F);
        RenderSettings settings;
        settings.scale = scale, settings.samples = static_cast<int>(number(5, 6));
        settings.wanted = [&](int x, int y) {
            return r.coverage.at(static_cast<int>(static_cast<float>(x) / scale),
                                 static_cast<int>(static_cast<float>(y) / scale));
        };
        const int width = static_cast<int>(static_cast<float>(r.coverage.width * 16) * scale),
                  height = static_cast<int>(static_cast<float>(r.coverage.height * 16) * scale);
        write_ppm(argv[3],
                  develop(r.work.scene,
                          render(r.work.scene, tracer, r.camera, width, height, settings), scale));
        return 0;
    }
    throw std::runtime_error("unknown command " + command);
}

} // namespace studio

int main(int argc, char **argv) {
    try {
        return studio::run(argc, argv);
    } catch (const std::exception &error) {
        std::cerr << "track_studio: " << error.what() << '\n';
        return 1;
    }
}

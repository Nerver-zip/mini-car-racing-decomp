#include "mcr/hd/lighting.hpp"

#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace hd = mcr::hd;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

template <typename Fn>
void expect_throws(Fn &&fn, const std::string &what) {
    bool threw = false;
    try {
        fn();
    } catch (const std::exception &) {
        threw = true;
    }
    check(threw, "expected throw: " + what);
}

void test_octahedral_round_trip() {
    const std::array<std::array<float, 3>, 10> normals{{
        {0.0F, 0.0F, 1.0F},
        {0.0F, 0.0F, -1.0F},
        {1.0F, 0.0F, 0.0F},
        {-1.0F, 0.0F, 0.0F},
        {0.0F, 1.0F, 0.0F},
        {0.0F, -1.0F, 0.0F},
        {0.57735F, 0.57735F, 0.57735F},
        {-0.6F, 0.3F, 0.74162F},
        {0.4F, -0.7F, -0.59161F},
        {-0.2F, -0.8F, 0.56569F},
    }};
    for (const auto &n : normals) {
        const auto enc = hd::encode_octahedral(n);
        const auto dec = hd::decode_octahedral(enc[0], enc[1]);
        const float dot = n[0] * dec[0] + n[1] * dec[1] + n[2] * dec[2];
        check(dot > 0.999F, "octahedral normal decode drifted too far: dot=" + std::to_string(dot));
    }
}

void test_json_round_trip_and_validation() {
    hd::TrackLighting src;
    src.enabled = true;
    src.headlights = true;
    src.ambient = {0.11F, 0.14F, 0.24F};
    src.shade_ambient = {0.04F, 0.06F, 0.12F};
    src.sky_light = {{0.5F, 0.5F, 0.70710678F}, {0.20F, 0.24F, 0.36F}};
    src.vehicle_exposure = 1.15F;
    src.ground_dynamic_scale = 1.25F;
    src.ground_exposure = 0.3F;
    src.specular_strength = 0.9F;
    src.headlight_scale = 1.1F;
    src.gbuffer = "night_test.gbuf";

    hd::EnvLight lamp;
    lamp.kind = hd::LightKind::point;
    lamp.position = {3.5F, -2.25F, 1.4F};
    lamp.color = {1.0F, 0.80F, 0.50F};
    lamp.intensity = 1.6F;
    lamp.range = 4.8F;
    lamp.affects_ground = false;
    lamp.affects_vehicles = true;
    lamp.layer = 0;
    lamp.tag = "streetlight";
    src.lights.push_back(lamp);

    hd::EnvLight beacon;
    beacon.kind = hd::LightKind::spot;
    beacon.position = {-4.0F, 6.0F, 1.8F};
    beacon.color = {0.2F, 0.95F, 0.55F};
    beacon.intensity = 1.2F;
    beacon.range = 3.5F;
    beacon.direction = {0.0F, 0.0F, -1.0F};
    beacon.inner_cone_deg = 22.0F;
    beacon.outer_cone_deg = 48.0F;
    beacon.affects_ground = true;
    beacon.affects_vehicles = true;
    beacon.pulse_hz = 1.5F;
    beacon.pulse_depth = 0.5F;
    beacon.tag = "beacon";
    src.lights.push_back(beacon);

    const std::string text = hd::format_track_lighting(src);
    const auto parsed = hd::parse_track_lighting(text);
    check(parsed.enabled && parsed.headlights, "enabled/headlights mismatch");
    check(parsed.gbuffer == "night_test.gbuf", "gbuffer name mismatch");
    check(parsed.lights.size() == 2U, "light count mismatch");
    check(parsed.lights[0].tag == "streetlight" && parsed.lights[0].layer == 0, "lamp mismatch");
    check(parsed.lights[1].kind == hd::LightKind::spot && parsed.lights[1].affects_ground &&
              std::abs(parsed.lights[1].pulse_hz - 1.5F) < 1e-4F,
          "beacon mismatch");

    expect_throws([] { (void)hd::parse_track_lighting("{invalid"); }, "malformed json");
    expect_throws([] { (void)hd::parse_track_lighting(R"({"schema": 99})"); }, "unknown schema");
    // A G-buffer is a file beside the lighting, on the systems of every player.
    for (const std::string path : {"../secret.gbuf", "/etc/secret.gbuf", "C:/secret.gbuf",
                                   "C:secret.gbuf", "\\\\\\\\host\\\\secret.gbuf"})
        expect_throws(
            [&] {
                (void)hd::parse_track_lighting(R"({"schema":1,"gbuffer":")" + path + "\"}");
            },
            "gbuffer outside the course folder: " + path);
    for (const std::string path : {"track.gbuf", "night/track.v2.gbuf"})
        check(hd::parse_track_lighting(R"({"schema":1,"gbuffer":")" + path + "\"}").gbuffer == path,
              "gbuffer beside the course: " + path);
    check(std::abs(parsed.ground_exposure - 0.3F) < 1e-4F, "ground exposure mismatch");
    check(hd::parse_track_lighting(R"({"schema":1})").ground_exposure == 1.0F,
          "lighting without a ground exposure leaves the ground alone");
    expect_throws([] { (void)hd::parse_track_lighting(R"({"schema":1,"ground_exposure":0})"); },
                  "black ground");
    expect_throws(
        [] {
            (void)hd::parse_track_lighting(
                R"({"schema":1,"lights":[{"type":"laser","position":[0,0,0]}]})");
        },
        "invalid light type");
    expect_throws(
        [] {
            (void)hd::parse_track_lighting(
                R"({"schema":1,"lights":[{"type":"point","position":[0,0,0],"range":-1}]})");
        },
        "negative light range");
    expect_throws(
        [] {
            (void)hd::parse_track_lighting(
                R"({"schema":1,"lights":[{"type":"point","position":[0,0,0],"layer":3}]})");
        },
        "invalid light layer");
}

void test_surface_gbuf_round_trip() {
    hd::SurfaceGbuf src;
    src.origin_x = -128;
    src.origin_y = 64;
    src.map_width = 64;
    src.map_height = 32;
    src.width = 32;
    src.height = 16;
    src.z_min = -1.0F;
    src.z_max = 3.0F;
    const std::size_t pixels = static_cast<std::size_t>(src.width * src.height);
    src.geom_rgba.resize(pixels * 4U);
    src.albedo_rgba.resize(pixels * 4U);
    for (int y = 0; y < src.height; ++y) {
        for (int x = 0; x < src.width; ++x) {
            const std::size_t i = static_cast<std::size_t>(y * src.width + x);
            const auto oct = hd::encode_octahedral(
                x < 16 ? std::array<float, 3>{0.0F, 0.0F, 1.0F}
                       : std::array<float, 3>{0.70710678F, 0.0F, 0.70710678F});
            const float z = -1.0F + 4.0F * (static_cast<float>(x) / 31.0F);
            const auto q = static_cast<std::uint16_t>(std::lround((z - src.z_min) / 4.0F * 65535.0F));
            src.geom_rgba[i * 4U + 0U] = oct[0];
            src.geom_rgba[i * 4U + 1U] = oct[1];
            src.geom_rgba[i * 4U + 2U] = static_cast<std::uint8_t>(q >> 8U);
            src.geom_rgba[i * 4U + 3U] = static_cast<std::uint8_t>(q & 0xffU);
            src.albedo_rgba[i * 4U + 0U] = static_cast<std::uint8_t>(x < 16 ? 80 : 190);
            src.albedo_rgba[i * 4U + 1U] = static_cast<std::uint8_t>(x < 16 ? 90 : 140);
            src.albedo_rgba[i * 4U + 2U] = static_cast<std::uint8_t>(x < 16 ? 110 : 70);
            src.albedo_rgba[i * 4U + 3U] = static_cast<std::uint8_t>(y * 12);
        }
    }

    const auto bytes = hd::write_surface_gbuf(src, 95);
    const auto decoded = hd::read_surface_gbuf(bytes);
    check(decoded.valid(), "decoded gbuf invalid");
    check(decoded.origin_x == src.origin_x && decoded.origin_y == src.origin_y, "origin mismatch");
    check(decoded.width == src.width && decoded.height == src.height, "dimensions mismatch");
    check(decoded.geom_rgba == src.geom_rgba, "lossless geometry plane must match byte-for-byte");
    for (std::size_t i = 0; i < pixels; ++i) {
        check(decoded.albedo_rgba[i * 4U + 3U] == src.albedo_rgba[i * 4U + 3U],
              "specularity channel must match byte-for-byte");
    }

    expect_throws([&] { (void)hd::read_surface_gbuf(std::span(bytes).first(12)); }, "truncated header");
    auto bad_magic = bytes;
    bad_magic[0] = std::byte{'X'};
    expect_throws([&] { (void)hd::read_surface_gbuf(bad_magic); }, "bad magic");
    expect_throws([&] { (void)hd::read_surface_gbuf(std::span(bytes).first(bytes.size() - 5)); },
                  "truncated payload");
}

// A wedge in model units: its front leans back by one unit for every unit up,
// from y 800 at the road to y 500 at the roof. Its rear is upright.
struct Wedge {
    mcr::render::NativeRaceBodyPreparedVertices body;
    std::vector<mcr::render::VehicleFace> faces;
};
Wedge wedge(std::int32_t front_half_width) {
    const auto f = front_half_width;
    Wedge w;
    w.body.vertices = {{-f, 800, 0},  {f, 800, 0},     {f, 500, 300},     {-f, 500, 300},
                       {-200, -400, 0}, {200, -400, 0}, {200, -400, 300}, {-200, -400, 300}};
    for (const std::uint32_t first : {0U, 4U}) {
        mcr::render::VehicleFace face;
        face.vertex_indices = {first, first + 1U, first + 2U, first + 3U};
        face.corner_count = 4U;
        w.faces.push_back(face);
    }
    return w;
}

void test_lamps_sit_on_the_bodywork() {
    constexpr float units = 4096.0F; // model units in one of the world
    const auto full = wedge(200), narrow = wedge(110);
    for (std::size_t m = 0; m < 8U; ++m) {
        const auto name = "model " + std::to_string(m) + ": ";
        for (const auto *car : {&full, &narrow}) {
            const auto rig = hd::vehicle_light_rig(m, car->body, car->faces);
            const auto &head = rig.headlights[1], &tail = rig.taillights[1];
            check(head[0] > 0.0F && rig.headlights[0][0] == -head[0] && tail[0] > 0.0F &&
                      rig.taillights[0][0] == -tail[0],
                  name + "lamps come in pairs, left and right");
            check(rig.headlight_range > 3.0F && rig.headlight_intensity > 2.0F,
                  name + "positive headlight throw");
            // Not above the body, not beside it, and no more than a hair before its paint.
            const float up = head[2] * units, ahead = head[1] * units - (800.0F - up);
            check(up > 0.0F && up < 180.0F, name + "a headlight is in the lower part of the body");
            check(ahead > 0.0F && ahead < 20.0F,
                  name + "a headlight is on the leaning front, off by " + std::to_string(ahead));
            check(head[0] * units <= (car == &full ? 200.0F : 110.0F),
                  name + "a headlight is not beside a narrow nose");
            const float behind = -400.0F - tail[1] * units;
            check(behind > 0.0F && behind < 20.0F, name + "a rear lamp is on the rear");
            check(tail[2] > 0.0F && tail[2] * units < 200.0F, name + "a rear lamp is on the body");
        }
    }
    // Faces that name missing corners are skipped, and a body without any still has lamps.
    auto broken = wedge(200);
    broken.faces[0].vertex_indices[2] = 99U;
    const auto rig = hd::vehicle_light_rig(0U, broken.body, broken.faces);
    check(std::abs(rig.headlights[1][1] * units - 800.0F) < 20.0F,
          "without a front face the lamp is at the end of the body");
    check(std::isfinite(hd::vehicle_light_rig(0U, {}, {}).headlights[0][1]), "an empty body");
}

// The pool of the headlights starts a little ahead of the car, with a dark gap before it.
void test_a_gap_stays_before_the_beams() {
    const auto car = wedge(200);
    constexpr float front = 800.0F / 4096.0F;
    for (std::size_t m = 0; m < 8U; ++m) {
        const auto name = "model " + std::to_string(m) + ": ";
        const auto rig = hd::vehicle_light_rig(m, car.body, car.faces);
        check(rig.beams[0][0] == -rig.beams[1][0] && rig.beams[1][0] > 0.0F,
              name + "beams come in pairs, left and right");
        for (const auto &beam : rig.beams) {
            // The steepest ray of the cone meets the level road first.
            const float steepest =
                rig.pitch_down_rad + rig.outer_cone_deg * std::numbers::pi_v<float> / 180.0F;
            const float gap = beam[1] + beam[2] / std::tan(steepest) - front;
            check(gap > 0.04F && gap < 0.12F,
                  name + "the beam starts a little ahead, got " + std::to_string(gap));
            // Higher, it would lose road: the light leaves out what lies 0.12 below it.
            check(beam[2] > rig.headlights[1][2] - 0.02F && beam[2] < 0.10F,
                  name + "the beam starts near the road, got " + std::to_string(beam[2]));
        }
        check(rig.fill[0] == 0.0F && rig.fill[1] > rig.beams[0][1] && rig.fill[2] < 0.12F,
              name + "the fill is between the beams, and its road is in reach");
        check(rig.fill_intensity < 0.2F * rig.headlight_intensity,
              name + "the fill is too weak to light the gap like a beam");
    }
    check(std::isfinite(hd::vehicle_light_rig(0U, {}, {}).beams[0][1]), "an empty body");
}

void test_every_quality_marches_for_shadows() {
    hd::TrackLighting lighting;
    lighting.enabled = true;
    lighting.ground_exposure = 0.3F;
    hd::CullView view;
    view.has_gbuf = true;
    for (const auto &[quality, steps] :
         {std::pair{hd::LightingQuality::low, 16.0F}, std::pair{hd::LightingQuality::medium, 20.0F},
          std::pair{hd::LightingQuality::high, 24.0F}}) {
        view.quality = quality;
        const auto block = hd::cull_and_pack_lights(lighting, view, {});
        check(block.gbuf_z[2] == steps, "the documented steps of a quality");
        check(block.tone[0] == 0.3F, "the ground exposure reaches the shader");
        check((block.tone[1] == 0.0F) == (quality == hd::LightingQuality::high),
              "only the high quality has a shadow for each headlight");
    }
    check(hd::disabled_lighting_block().tone[0] == 1.0F, "without lighting the ground is as baked");
}

void test_spatial_culling_and_budgets() {
    hd::TrackLighting lighting;
    lighting.enabled = true;
    lighting.headlights = true;
    for (int i = 0; i < 100; ++i) {
        hd::EnvLight l;
        l.position = {static_cast<float>(i % 10) * 0.4F - 2.0F,
                      static_cast<float>(i / 10) * 0.4F - 2.0F, 0.8F};
        l.color = {1.0F, 0.85F, 0.6F};
        l.intensity = 1.0F;
        l.range = 3.5F;
        l.affects_ground = false;
        l.affects_vehicles = true;
        lighting.lights.push_back(l);
    }
    // Add one far-off light that must be culled out of the view.
    hd::EnvLight far_light;
    far_light.position = {40.0F, 40.0F, 1.0F};
    far_light.intensity = 50.0F;
    far_light.range = 2.0F;
    far_light.affects_ground = true;
    lighting.lights.push_back(far_light);

    std::vector<hd::DynamicLightInput> dyn;
    hd::DynamicLightInput head;
    head.kind = hd::LightKind::spot;
    head.position = {0.0F, 0.0F, 0.1F};
    head.direction = {1.0F, 0.0F, -0.1F};
    head.intensity = 4.0F;
    head.range = 5.0F;
    head.affects_ground = true;
    head.affects_vehicles = true;
    head.priority = 100;
    dyn.push_back(head);

    hd::CullView view;
    view.x = -400.0;
    view.y = -300.0;
    view.width = 800.0;
    view.height = 600.0;
    view.camera_matrix = {199.12127F, 199.12127F, 0.0F, 0.0F,
                          -68.10348F, 68.10348F, 264.61744F, 0.0F,
                          0.0F, 0.0F, 1.0F, 0.0F,
                          0.0F, 0.0F, 0.0F, 1.0F};
    view.camera_offsets = {0.0F, 0.0F};
    view.quality = hd::LightingQuality::low;

    const auto low = hd::cull_and_pack_lights(lighting, view, dyn);
    check(low.ambient[3] > 0.5F, "dynamic lighting flag must be on");
    check(low.counts[0] == 1, "only in-view headlight should be in ground slots, far light culled");
    check(low.counts[2] == 24, "low quality budget must cap total lights at 24");
    check(low.lights[0].pos_range[3] == 5.0F, "ground-affecting headlight must be packed first");

    view.quality = hd::LightingQuality::high;
    const auto high = hd::cull_and_pack_lights(lighting, view, dyn);
    check(high.counts[2] == static_cast<std::int32_t>(hd::max_gpu_lights),
          "high quality budget must pack up to 64 lights");
}

// Lights that blink must not take turns when there is no room for all of them.
void test_steady_lights_rank_by_place() {
    hd::TrackLighting lighting;
    lighting.enabled = true;
    hd::CullView view{-400.0, -300.0, 800.0, 600.0};
    view.camera_matrix = {199.12127F, 199.12127F, 0.0F, 0.0F, -68.10348F, 68.10348F,
                          264.61744F, 0.0F,       0.0F, 0.0F, 1.0F,       0.0F,
                          0.0F,       0.0F,       0.0F, 1.0F};
    view.quality = hd::LightingQuality::low;
    const auto nearest_kept = [&](bool steady) {
        std::vector<hd::DynamicLightInput> lights(30);
        for (std::size_t i = 0; i < lights.size(); ++i) {
            lights[i].position = {0.05F * static_cast<float>(i), 0.0F, 0.0F};
            lights[i].intensity = i == 0U ? 0.1F : 1.0F; // the nearest one is at its darkest
            lights[i].range = 1.0F;
            lights[i].steady_rank = steady;
        }
        const auto block = hd::cull_and_pack_lights(lighting, view, lights);
        check(block.counts[0] == 24, "low quality has room for 24 lights");
        for (std::size_t i = 0; i < 24U; ++i)
            if (block.lights[i].pos_range[0] == 0.0F) return true;
        return false;
    };
    check(nearest_kept(true), "a steady light keeps its place while it is dark");
    check(!nearest_kept(false), "other lights rank by what they give");
}

// The shader tells a point light with shadows by these words.
void test_only_flagged_point_lights_ask_for_shadows() {
    hd::TrackLighting lighting;
    lighting.enabled = true;
    hd::CullView view{-400.0, -300.0, 800.0, 600.0};
    view.camera_matrix = {199.12127F, 199.12127F, 0.0F, 0.0F, -68.10348F, 68.10348F,
                          264.61744F, 0.0F,       0.0F, 0.0F, 1.0F,       0.0F,
                          0.0F,       0.0F,       0.0F, 1.0F};
    std::vector<hd::DynamicLightInput> lights(1);
    const auto packed = [&] { return hd::cull_and_pack_lights(lighting, view, lights).lights[0]; };
    check(packed().dir_inner == std::array{0.0F, 0.0F, -1.0F, 2.0F} &&
              packed().outer_flags[0] == -2.0F,
          "a point light without the flag is packed as before");
    lights[0].shadow_height = 0.14F;
    check(packed().dir_inner[3] == 3.0F && packed().outer_flags[0] == 0.14F,
          "a point light with shadows carries its height");
    lights[0].kind = hd::LightKind::spot;
    check(packed().dir_inner[3] < 1.0F, "a headlight ignores the flag");
}

} // namespace

int main() {
    try {
        test_octahedral_round_trip();
        test_json_round_trip_and_validation();
        test_surface_gbuf_round_trip();
        test_lamps_sit_on_the_bodywork();
    test_a_gap_stays_before_the_beams();
        test_every_quality_marches_for_shadows();
        test_spatial_culling_and_budgets();
        test_steady_lights_rank_by_place();
        test_only_flagged_point_lights_ask_for_shadows();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "lighting test failed: " << error.what() << '\n';
        return 1;
    }
}

#include "mcr/hd/lighting.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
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
    expect_throws(
        [] {
            (void)hd::parse_track_lighting(
                R"({"schema":1,"gbuffer":"../secret.gbuf","lights":[]})");
        },
        "path traversal in gbuffer");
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

void test_vehicle_light_rigs() {
    for (std::size_t m = 0; m < 8U; ++m) {
        const auto rig = hd::vehicle_light_rig(m);
        check(rig.headlights[0][0] < 0.0F && rig.headlights[1][0] > 0.0F,
              "headlights must be left/right symmetric");
        check(std::abs(rig.headlights[0][0] + rig.headlights[1][0]) < 1e-5F,
              "headlights X symmetry");
        check(rig.headlights[0][1] > 0.0F && rig.taillights[0][1] < 0.0F,
              "headlights front, taillights rear");
        check(rig.headlight_range > 3.0F && rig.headlight_intensity > 2.0F,
              "positive headlight throw");
    }
    const auto pickup = hd::vehicle_light_rig(3U);
    const auto meloreas = hd::vehicle_light_rig(6U);
    check(pickup.headlights[0][2] > meloreas.headlights[0][2],
          "pickup lamps should mount higher than low-slung Meloreas");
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

} // namespace

int main() {
    try {
        test_octahedral_round_trip();
        test_json_round_trip_and_validation();
        test_surface_gbuf_round_trip();
        test_vehicle_light_rigs();
        test_spatial_culling_and_budgets();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "lighting test failed: " << error.what() << '\n';
        return 1;
    }
}

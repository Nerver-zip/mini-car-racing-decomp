#include "mcr/hd/lighting.hpp"
#include "mcr/hd/painter.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_gl_config.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// Verifies the OpenGL dynamic lighting shader on ground and 3D vehicle faces:
// - disabled lighting matches the unlit original path;
// - spotlights illuminate dark shadowed ground using G-buffer albedo + normal;
// - solid walls in the heightmap cast headlight shadows while elevated overpass
//   decks (mask.r == 1) let ground headlights pass underneath without lighting the deck;
// - 3D vehicle roof/hood/rear faces respond coherently to moving streetlights and
//   headlights, including inside map shadows (mask.b == 1).
namespace {

namespace hd = mcr::hd;

constexpr int kW = 256, kH = 192;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

struct Frame {
    int w{}, h{};
    std::vector<std::uint8_t> rgba;
    [[nodiscard]] std::array<int, 3> rgb(int x, int y) const {
        const int row = h - 1 - std::clamp(y, 0, h - 1);
        const int col = std::clamp(x, 0, w - 1);
        const std::size_t idx = static_cast<std::size_t>(row * w + col) * 4U;
        return {rgba[idx], rgba[idx + 1U], rgba[idx + 2U]};
    }
    [[nodiscard]] int luma(int x, int y) const {
        const auto c = rgb(x, y);
        return (c[0] * 3 + c[1] * 6 + c[2]) / 10;
    }
};

Frame read_surface(hd::Painter &painter, hd::Painter::Surface &surface) {
    painter.flush();
    Frame f{surface.image.width, surface.image.height, {}};
    f.rgba.resize(static_cast<std::size_t>(f.w * f.h * 4));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, f.w, f.h, GL_RGBA, GL_UNSIGNED_BYTE, f.rgba.data());
    return f;
}

std::array<double, 2> to_map(const std::array<float, 16> &m, std::array<double, 3> p) {
    return {m[0] * p[0] + m[1] * p[1] + m[2] * p[2], -(m[4] * p[0] + m[5] * p[1] + m[6] * p[2])};
}

void test_ground_headlights_and_occlusion(hd::Painter &painter) {
    const auto cam = mcr::render::original_race_camera_matrix();
    const double origin_x = -260.0, origin_y = -200.0;
    const double span_w = 520.0, span_h = 400.0;

    // Dark shadowed asphalt texture (almost black in baked output).
    std::vector<std::uint8_t> ground_px(static_cast<std::size_t>(kW * kH * 4));
    for (std::size_t i = 0; i < ground_px.size(); i += 4U) {
        ground_px[i + 0U] = 10U;
        ground_px[i + 1U] = 12U;
        ground_px[i + 2U] = 16U;
        ground_px[i + 3U] = 255U;
    }
    auto ground_tex = painter.upload(
        {hd::PixelFormat::rgba8, kW, kH, 1, std::as_bytes(std::span(ground_px)), false});

    // Build G-buffer at 1:1 over [origin_x, origin_x + span_w] x [origin_y, origin_y + span_h].
    const int gw = static_cast<int>(span_w), gh = static_cast<int>(span_h);
    std::vector<std::uint8_t> geom(static_cast<std::size_t>(gw * gh * 4));
    std::vector<std::uint8_t> albedo(static_cast<std::size_t>(gw * gh * 4));
    std::vector<std::uint16_t> mask_bits(static_cast<std::size_t>(gw * gh), 0x000FU);
    const float z_min = -0.5F, z_max = 2.0F;
    const auto set_cell = [&](int x, int y, float z, std::array<float, 3> n, std::uint16_t mbit) {
        const std::size_t i = static_cast<std::size_t>(y * gw + x);
        const auto oct = hd::encode_octahedral(n);
        const auto q =
            static_cast<std::uint16_t>(std::lround(std::clamp((z - z_min) / (z_max - z_min), 0.0F, 1.0F) * 65535.0F));
        geom[i * 4U + 0U] = oct[0];
        geom[i * 4U + 1U] = oct[1];
        geom[i * 4U + 2U] = static_cast<std::uint8_t>(q >> 8U);
        geom[i * 4U + 3U] = static_cast<std::uint8_t>(q & 0xffU);
        albedo[i * 4U + 0U] = 185U;
        albedo[i * 4U + 1U] = 185U;
        albedo[i * 4U + 2U] = 195U;
        albedo[i * 4U + 3U] = 70U;
        mask_bits[i] = mbit;
    };
    // Place a solid wall at world x in [0.55, 0.72], y in [-0.25, 0.25], z = 0.65 (blocks light!),
    // and an overpass deck at world x in [0.55, 0.75], y in [-0.90, -0.45], z = 1.25 with hides_ground.
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            const double mx = origin_x + x + 0.5;
            const double my = origin_y + y + 0.5;
            const double sum = mx / cam[0];
            const double diff = -my / cam[5];
            const double wx = (sum - diff) * 0.5;
            const double wy = (sum + diff) * 0.5;
            if (wx >= 0.55 && wx <= 0.72 && wy >= -0.22 && wy <= 0.22)
                set_cell(x, y, 0.65F, {-1.0F, 0.0F, 0.0F}, 0x000FU);
            else if (wx >= 0.50 && wx <= 0.78 && wy >= -1.05 && wy <= -0.40)
                set_cell(x, y, 1.25F, {0.0F, 0.0F, 1.0F}, 0xF00FU); // hides_ground = overpass
            else if (wx >= 0.55 && wx <= 0.72 && wy >= 0.45 && wy <= 0.95)
                set_cell(x, y, 0.45F, {-1.0F, 0.0F, 0.0F}, 0x000FU); // a garden wall
            else if (wx > 0.78 && wx <= 1.60 && wy >= -1.40 && wy <= -0.80)
                set_cell(x, y, -0.20F, {-0.6F, 0.0F, 0.8F}, 0x00FFU); // a bank below the road,
                                                                     // whose edge the deck hides
            else
                set_cell(x, y, 0.0F, {0.0F, 0.0F, 1.0F}, 0x00FFU); // shaded road
        }
    }
    auto g_tex = painter.upload(
        {hd::PixelFormat::rgba8, gw, gh, 1, std::as_bytes(std::span(geom)), false});
    auto a_tex = painter.upload(
        {hd::PixelFormat::rgba8, gw, gh, 1, std::as_bytes(std::span(albedo)), false});
    auto m_tex = painter.upload(
        {hd::PixelFormat::rgba4, gw, gh, 1, std::as_bytes(std::span(mask_bits)), false});
    m_tex.x = static_cast<float>(origin_x), m_tex.y = static_cast<float>(origin_y);
    m_tex.w = static_cast<float>(gw), m_tex.h = static_cast<float>(gh);

    hd::Painter::Surface surf;
    painter.resize(surf, gw, gh, 1);

    const auto render_ground = [&](const hd::GpuLightingBlock &block) {
        painter.begin();
        painter.view({painter.target(surf), 0, 0, gw, gh, {origin_x, origin_y, span_w, span_h},
                      true, false});
        painter.clear({0, 0, 0, 1});
        painter.mask(&m_tex);
        painter.gbuffer(&g_tex, &a_tex);
        painter.lighting(block);
        painter.rectangle(hd::Paint::ground, &ground_tex, {origin_x, origin_y, span_w, span_h});
        const auto f = read_surface(painter, surf);
        painter.end();
        return f;
    };

    // 1. Disabled lighting: pixel values must match the dark baked texture exactly.
    const auto unlit = render_ground(hd::disabled_lighting_block());
    const auto pt_px = [&](std::array<double, 3> wp) -> std::array<int, 2> {
        const auto mp = to_map(cam, wp);
        return {static_cast<int>(std::floor(mp[0] - origin_x)),
                static_cast<int>(std::floor(mp[1] - origin_y))};
    };
    const auto front_px = pt_px({0.35, 0.0, 0.0});
    check(unlit.rgb(front_px[0], front_px[1]) == std::array<int, 3>{10, 12, 16},
          "disabled lighting must leave ground pixels unchanged");

    // 2. Spotlight aimed along +X at y=0 (hits wall at x=0.55..0.72) AND another along +X at y=-0.7
    // (passes underneath overpass at x=0.50..0.78).
    hd::TrackLighting cfg;
    cfg.enabled = true;
    cfg.headlights = true;
    std::vector<hd::DynamicLightInput> dyn;
    for (float y : {0.0F, -0.72F}) {
        hd::DynamicLightInput spot;
        spot.kind = hd::LightKind::spot;
        spot.position = {-0.10F, y, 0.10F};
        spot.direction = {0.99F, 0.0F, -0.10F};
        spot.color = {1.0F, 0.95F, 0.85F};
        spot.intensity = 4.5F;
        spot.range = 4.0F;
        spot.inner_cone_deg = 16.0F;
        spot.outer_cone_deg = 32.0F;
        spot.affects_ground = true;
        spot.affects_vehicles = true;
        spot.layer = 0;
        dyn.push_back(spot);
    }
    hd::CullView cv{origin_x, origin_y, span_w, span_h, cam, {0.0F, 0.0F}, 0.0,
                    hd::LightingQuality::high, true,
                    {static_cast<float>(origin_x), static_cast<float>(origin_y),
                     static_cast<float>(gw), static_cast<float>(gh)},
                    z_min, z_max};
    const auto lit = render_ground(hd::cull_and_pack_lights(cfg, cv, dyn));

    // The wall stops the light at every quality and from any distance in front of it.
    for (const auto quality :
         {hd::LightingQuality::low, hd::LightingQuality::medium, hd::LightingQuality::high})
        for (int step = 0; step < 16; ++step) {
            const float from = 0.35F - 0.06F * static_cast<float>(step);
            auto lamps = dyn;
            lamps[0].position = {from, 0.75F, 0.10F};
            lamps.push_back(lamps[0]); // the other headlight of the car
            lamps.back().position[1] = 0.65F;
            auto view = cv;
            view.quality = quality;
            const auto shown = render_ground(hd::cull_and_pack_lights(cfg, view, lamps));
            const auto behind = pt_px({1.10, 0.70, 0.0});
            const auto before = pt_px({0.52, 0.70, 0.0});
            check(from > 0.2F || shown.luma(before[0], before[1]) > 60,
                  "the light must reach the wall from " + std::to_string(from) + ", got " +
                      std::to_string(shown.luma(before[0], before[1])));
            check(shown.luma(behind[0], behind[1]) < 35,
                  "a wall must stop light at quality " + std::to_string(static_cast<int>(quality)) +
                      " from " + std::to_string(from) + ", got " +
                      std::to_string(shown.luma(behind[0], behind[1])));
        }

    // Dimming takes the unlit ground down and leaves what a lamp already lit.
    {
        std::vector<std::uint8_t> halves(static_cast<std::size_t>(kW * kH * 4), 255U);
        for (std::size_t i = 0; i < halves.size(); i += 4U)
            if ((i / 4U) % static_cast<std::size_t>(kW) < static_cast<std::size_t>(kW / 2))
                halves[i] = halves[i + 1U] = halves[i + 2U] = 40U;
            else halves[i] = halves[i + 1U] = halves[i + 2U] = 230U;
        auto baked = painter.upload(
            {hd::PixelFormat::rgba8, kW, kH, 1, std::as_bytes(std::span(halves)), false});
        std::swap(ground_tex, baked);
        auto night = cfg;
        night.ground_exposure = 0.3F;
        const auto as_baked = render_ground(hd::cull_and_pack_lights(cfg, cv, {}));
        const auto dimmed = render_ground(hd::cull_and_pack_lights(night, cv, {}));
        std::swap(ground_tex, baked);
        hd::Painter::release(baked);
        check(as_baked.luma(gw / 4, gh / 2) == 40 && as_baked.luma(gw * 3 / 4, gh / 2) == 230,
              "without dimming the ground stays as baked");
        const int dark = dimmed.luma(gw / 4, gh / 2);
        check(dark > 15 && dark < 30, "unlit ground must dim, got " + std::to_string(dark));
        check(std::abs(dimmed.luma(gw * 3 / 4, gh / 2) - 230) <= 1, "a lamp pool must stay bright");
    }

    const auto behind_px = pt_px({-0.55, 0.0, 0.0});
    const auto in_beam_px = pt_px({0.35, 0.0, 0.0});
    const auto behind_wall_px = pt_px({1.10, 0.0, 0.0});
    const auto under_pass_beyond_px = pt_px({1.10, -0.72, 0.0});
    const auto bank_px = pt_px({0.90, -0.72, -0.20});
    const auto deck_top_px = pt_px({0.64, -0.72, 1.25});
    // The cells above are laid out by their place at height 0, the deck's too.
    const auto deck_px = pt_px({0.64, -0.72, 0.0});

    check(lit.rgb(behind_px[0], behind_px[1]) == std::array<int, 3>{10, 12, 16},
          "area behind spotlight must stay unlit");
    check(lit.luma(in_beam_px[0], in_beam_px[1]) > 90,
          "shadowed road inside headlight cone must brighten strongly, got " +
              std::to_string(lit.luma(in_beam_px[0], in_beam_px[1])));
    check(lit.luma(behind_wall_px[0], behind_wall_px[1]) < 35,
          "solid wall must cast dynamic shadow behind it, got " +
              std::to_string(lit.luma(behind_wall_px[0], behind_wall_px[1])));
    check(lit.luma(under_pass_beyond_px[0], under_pass_beyond_px[1]) > 55,
          "ground headlight must shine underneath overpass deck, got " +
              std::to_string(lit.luma(under_pass_beyond_px[0], under_pass_beyond_px[1])));
    const auto under = render_ground(hd::cull_and_pack_lights(cfg, cv, std::span(dyn).last(1)));
    check(under.luma(bank_px[0], bank_px[1]) < 35,
          "a bank behind the edge of a road under a deck must stay dark, got " +
              std::to_string(under.luma(bank_px[0], bank_px[1])));
    check(under.luma(under_pass_beyond_px[0], under_pass_beyond_px[1]) > 55,
          "the road beyond the deck must stay lit, got " +
              std::to_string(under.luma(under_pass_beyond_px[0], under_pass_beyond_px[1])));
    // Where the road dips under a deck, it lies below the line that the lamp follows.
    std::vector<hd::DynamicLightInput> higher(dyn.end() - 1, dyn.end());
    higher[0].position[2] += 0.06F;
    const auto dip = render_ground(hd::cull_and_pack_lights(cfg, cv, higher));
    check(dip.luma(under_pass_beyond_px[0], under_pass_beyond_px[1]) > 55,
          "a road that dips under a deck must stay lit, got " +
              std::to_string(dip.luma(under_pass_beyond_px[0], under_pass_beyond_px[1])));
    // The close glow of a car has no shadows. It stays on the road all the same.
    std::vector<hd::DynamicLightInput> glow(1);
    glow[0].position = {0.60F, -0.72F, 0.10F};
    glow[0].intensity = 1.5F;
    glow[0].range = 1.2F;
    glow[0].layer = 0;
    const auto all_round = render_ground(hd::cull_and_pack_lights(cfg, cv, glow));
    glow[0].road_only = true;
    const auto on_road = render_ground(hd::cull_and_pack_lights(cfg, cv, glow));
    const auto beside_px = pt_px({0.35, -0.45, 0.0});
    check(all_round.luma(bank_px[0], bank_px[1]) > 60 && on_road.luma(bank_px[0], bank_px[1]) < 35,
          "the glow of a car must not reach a bank below its road, got " +
              std::to_string(all_round.luma(bank_px[0], bank_px[1])) + " and " +
              std::to_string(on_road.luma(bank_px[0], bank_px[1])));
    check(on_road.luma(beside_px[0], beside_px[1]) > 60 &&
              on_road.rgb(beside_px[0], beside_px[1]) == all_round.rgb(beside_px[0], beside_px[1]),
          "the glow of a car must light its road as before, got " +
              std::to_string(on_road.luma(beside_px[0], beside_px[1])));
    check(lit.rgb(deck_px[0], deck_px[1]) == std::array<int, 3>{10, 12, 16},
          "a ground headlight must leave the deck as it is");
    // An explosion shines all round. With the shadow flag walls stop it at every quality.
    std::vector<hd::DynamicLightInput> blast(1);
    blast[0].color = {1.0F, 0.50F, 0.12F};
    blast[0].intensity = 5.5F;
    blast[0].range = 4.2F;
    blast[0].layer = 0;
    const auto beyond_wall_px = pt_px({1.10, 0.70, 0.0});
    for (const auto quality :
         {hd::LightingQuality::low, hd::LightingQuality::medium, hd::LightingQuality::high})
        for (int step = 0; step < 8; ++step) {
            const float from = 0.40F - 0.13F * static_cast<float>(step);
            const auto name = " at quality " + std::to_string(static_cast<int>(quality)) +
                              " from " + std::to_string(from);
            auto view = cv;
            view.quality = quality;
            blast[0].position = {from, 0.70F, 0.14F};
            blast[0].shadow_height = 0.14F;
            const auto stopped = render_ground(hd::cull_and_pack_lights(cfg, view, blast));
            blast[0].shadow_height = 0.0F;
            const auto open = render_ground(hd::cull_and_pack_lights(cfg, view, blast));
            const auto luma = [&](const Frame &f, const std::array<int, 2> &px) {
                return f.luma(px[0], px[1]);
            };
            check(luma(stopped, beyond_wall_px) < 20,
                  "a wall must stop an explosion" + name + ", got " +
                      std::to_string(luma(stopped, beyond_wall_px)));
            check(luma(open, beyond_wall_px) > 40,
                  "a point light without the flag must shine as before" + name + ", got " +
                      std::to_string(luma(open, beyond_wall_px)));
            // Nothing stands between the light and the road beside it.
            const auto near_px = pt_px({from - 0.40, 0.70, 0.0});
            const auto side_px = pt_px({from, 0.10, 0.0});
            for (const auto &px : {near_px, side_px})
                check(luma(stopped, px) > 60 && stopped.rgb(px[0], px[1]) == open.rgb(px[0], px[1]),
                      "the road around an explosion must stay lit" + name + ", got " +
                          std::to_string(luma(stopped, px)));
        }
    // Below the deck it lights its own road, and neither the deck nor the bank below that road.
    for (const auto quality :
         {hd::LightingQuality::low, hd::LightingQuality::medium, hd::LightingQuality::high}) {
        const auto name = " at quality " + std::to_string(static_cast<int>(quality));
        auto view = cv;
        view.quality = quality;
        blast[0].position = {0.64F, -0.72F, 0.14F};
        blast[0].shadow_height = 0.14F;
        const auto below = render_ground(hd::cull_and_pack_lights(cfg, view, blast));
        blast[0].shadow_height = 0.0F;
        const auto open = render_ground(hd::cull_and_pack_lights(cfg, view, blast));
        const auto shown = [&](const std::array<int, 2> &px) { return below.luma(px[0], px[1]); };
        check(shown(under_pass_beyond_px) > 60 && shown(pt_px({0.20, -0.72, 0.0})) > 60,
              "an explosion below a deck must light its road" + name + ", got " +
                  std::to_string(shown(under_pass_beyond_px)) + " and " +
                  std::to_string(shown(pt_px({0.20, -0.72, 0.0}))));
        for (const double x : {0.10, 0.30, 1.05, 1.10}) {
            const auto px = pt_px({x, -0.72, 0.0});
            check(below.rgb(px[0], px[1]) == open.rgb(px[0], px[1]),
                  "its own road must not lose light below a deck" + name + ", at " +
                      std::to_string(x));
        }
        check(below.rgb(deck_px[0], deck_px[1]) == std::array<int, 3>{10, 12, 16},
              "an explosion below a deck must not light the deck" + name);
        check(shown(bank_px) < 25, "an explosion below a deck must not light the bank below it" +
                                       name + ", got " + std::to_string(shown(bank_px)));
    }

    check(lit.luma(deck_top_px[0], deck_top_px[1]) <= 18,
          "ground headlight must not bleed up onto overhead bridge deck, got " +
              std::to_string(lit.luma(deck_top_px[0], deck_top_px[1])));

    hd::Painter::release(surf);
    hd::Painter::release(ground_tex);
    hd::Painter::release(g_tex);
    hd::Painter::release(a_tex);
    hd::Painter::release(m_tex);
}

void test_vehicle_body_normals_and_shade_lights(hd::Painter &painter) {
    const auto cam = mcr::render::original_race_camera_matrix();
    // Left half of mask is open (0x000F), right half is shaded under a bridge (0x00FF).
    std::vector<std::uint16_t> mask_bits(static_cast<std::size_t>(kW * kH));
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x)
            mask_bits[static_cast<std::size_t>(y * kW + x)] = x < kW / 2 ? 0x000FU : 0x00FFU;
    auto m_tex = painter.upload(
        {hd::PixelFormat::rgba4, kW, kH, 1, std::as_bytes(std::span(mask_bits)), false});
    m_tex.x = 0, m_tex.y = 0, m_tex.w = kW, m_tex.h = kH;

    hd::Painter::Surface surf;
    painter.resize(surf, kW, kH, 1);

    // Three car-body panels at different orientations:
    //   [0..80]: front hood facing (+1, 0, 0.35)
    //   [80..160]: roof facing (0, 0, 1)
    //   [160..240]: rear deck facing (-1, 0, 0.35)
    const auto draw_panels = [&](const hd::GpuLightingBlock &block, float map_offset_x) {
        painter.begin();
        painter.view({painter.target(surf), 0, 0, kW, kH, {0, 0, kW, kH}, true, false});
        painter.clear({0, 0, 0, 1});
        painter.mask(&m_tex);
        painter.lighting(block);
        const auto quad = [&](double x0, double x1, std::array<float, 3> wpos,
                              std::array<float, 3> wnorm) {
            const hd::Color paint{0.85F, 0.25F, 0.20F, 1.0F};
            auto c0 = painter.corner({x0, 20}, 0, 0, paint, -1.84F, 0.0F);
            auto c1 = painter.corner({x1, 20}, 1, 0, paint, -1.84F, 0.0F);
            auto c2 = painter.corner({x1, 160}, 1, 1, paint, -1.84F, 0.0F);
            auto c3 = painter.corner({x0, 160}, 0, 1, paint, -1.84F, 0.0F);
            for (auto *c : {&c0, &c1, &c2, &c3}) {
                c->map[0] = map_offset_x;
                c->map[1] = 80.0F;
                c->world[0] = wpos[0], c->world[1] = wpos[1], c->world[2] = wpos[2];
                c->normal[0] = wnorm[0], c->normal[1] = wnorm[1], c->normal[2] = wnorm[2];
            }
            painter.quad(hd::Paint::face, nullptr, {c0, c1, c2, c3}, hd::Layer::ground);
        };
        quad(10, 80, {0.15F, 0.0F, 0.08F}, {0.94F, 0.0F, 0.34F});
        quad(85, 155, {0.00F, 0.0F, 0.14F}, {0.0F, 0.0F, 1.0F});
        quad(160, 230, {-0.15F, 0.0F, 0.08F}, {-0.94F, 0.0F, 0.34F});
        const auto f = read_surface(painter, surf);
        painter.end();
        return f;
    };

    hd::TrackLighting cfg;
    cfg.enabled = true;
    cfg.headlights = true;
    cfg.ambient = {0.12F, 0.15F, 0.22F};
    cfg.shade_ambient = {0.04F, 0.05F, 0.10F};
    cfg.sky_light = {{0.0F, 0.0F, 1.0F}, {0.16F, 0.20F, 0.30F}};

    hd::CullView cv{-400.0, -400.0, 800.0, 800.0, cam, {0.0F, 0.0F}, 0.0,
                    hd::LightingQuality::high, false, {}, -1.0F, 2.0F};

    // Streetlight in FRONT of car (+X): front hood must be brighter than rear!
    hd::DynamicLightInput front_lamp;
    front_lamp.kind = hd::LightKind::point;
    front_lamp.position = {1.1F, 0.0F, 0.7F};
    front_lamp.color = {1.0F, 0.85F, 0.55F};
    front_lamp.intensity = 2.8F;
    front_lamp.range = 4.5F;
    front_lamp.affects_ground = false;
    front_lamp.affects_vehicles = true;
    const auto lit_front =
        draw_panels(hd::cull_and_pack_lights(cfg, cv, std::array{front_lamp}), 30.0F);
    check(lit_front.luma(45, 90) > lit_front.luma(195, 90) + 30,
          "front hood must be much brighter than rear when approaching streetlight");

    // Streetlight BEHIND car (-X): rear must be brighter than front hood!
    front_lamp.position = {-1.1F, 0.0F, 0.7F};
    const auto lit_rear =
        draw_panels(hd::cull_and_pack_lights(cfg, cv, std::array{front_lamp}), 30.0F);
    check(lit_rear.luma(195, 90) > lit_rear.luma(45, 90) + 30,
          "rear must be much brighter than front hood after passing streetlight");

    // Shaded car (map_x = 200 -> mask.b = 1) darkens ambient without lights,
    // yet brightens dramatically when another car's headlight shines on its rear!
    const auto dark_open = draw_panels(hd::cull_and_pack_lights(cfg, cv, {}), 30.0F);
    const auto dark_shaded = draw_panels(hd::cull_and_pack_lights(cfg, cv, {}), 200.0F);
    check(dark_shaded.luma(120, 90) < dark_open.luma(120, 90) - 10,
          "shaded vehicle roof must be darker than open roof");

    hd::DynamicLightInput pursuer_headlight;
    pursuer_headlight.kind = hd::LightKind::spot;
    pursuer_headlight.position = {-1.2F, 0.0F, 0.12F};
    pursuer_headlight.direction = {1.0F, 0.0F, -0.04F};
    pursuer_headlight.color = {1.0F, 0.96F, 0.88F};
    pursuer_headlight.intensity = 4.5F;
    pursuer_headlight.range = 5.0F;
    pursuer_headlight.inner_cone_deg = 20.0F;
    pursuer_headlight.outer_cone_deg = 42.0F;
    pursuer_headlight.affects_ground = true;
    pursuer_headlight.affects_vehicles = true;
    pursuer_headlight.layer = 0;
    const auto shaded_lit =
        draw_panels(hd::cull_and_pack_lights(cfg, cv, std::array{pursuer_headlight}), 200.0F);
    check(shaded_lit.luma(195, 90) > dark_shaded.luma(195, 90) + 60,
          "pursuing car headlights must illuminate shaded vehicle rear inside shadow");

    hd::Painter::release(surf);
    hd::Painter::release(m_tex);
}

} // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO) || !mcr::render::configure_native_gl()) {
        std::cerr << "SDL: " << SDL_GetError() << '\n';
        return 1;
    }
    auto *window =
        SDL_CreateWindow("painter lighting test", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    const auto context = window ? SDL_GL_CreateContext(window) : nullptr;
    int result = 1;
    std::string missing;
    if (!context) {
        std::cerr << "OpenGL: " << SDL_GetError() << '\n';
    } else if (!mcr::render::gl::load(&missing)) {
        std::cerr << "the driver has no " << missing << '\n';
    } else {
        try {
            hd::Painter painter;
            test_ground_headlights_and_occlusion(painter);
            test_vehicle_body_normals_and_shade_lights(painter);
            result = 0;
        } catch (const std::exception &error) {
            std::cerr << "painter lighting test failed: " << error.what() << '\n';
        }
    }
    if (context) SDL_GL_DestroyContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

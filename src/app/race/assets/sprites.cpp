#include "sprites.hpp"

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <exception>
#include <iostream>
#include <limits>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

namespace mcr::app::race {

RaceSprites::RaceSprites(DatFile &dat) {
    try {
        fire_sprite_bank_data = dat.read(357U, 8U * 1024U * 1024U, "BM15 fire sprite");
        fire_sprite_bank = formats::find_bm15_fire_bank(fire_sprite_bank_data);
        spark_sprite_bank = formats::find_bm15_spark_bank(fire_sprite_bank_data);
        for (const auto [offset, frames, bank] :
             {std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  459151U, 9U, &emp_hit_sprite_bank),
              std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  501246U, 30U, &emp_active_sprite_bank),
              std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  130138U, 10U, &impact_slot11_sprite_bank),
              std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  142829U, 23U, &impact_slot12_sprite_bank),
              std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  178661U, 19U, &impact_slot13_sprite_bank),
              std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  222645U, 22U, &fire_slot14_sprite_bank),
              std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  565031U, 9U, &impact_slot19_sprite_bank),
              std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank> *>(
                  575374U, 29U, &impact_slot20_sprite_bank)}) {
            if (fire_sprite_bank_data.size() <= offset) continue;
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(offset));
            if (const auto *candidate = std::get_if<formats::Bm15SpriteBank>(&parsed);
                candidate && candidate->frames.size() == frames)
                *bank = *candidate;
        }
        // Effect entries 3, 1, 0 and 2 supply Swarmer, Missile, Homing and EMP models.
        // Source data stays local to the user's canonical resource.
        for (const auto [offset, expected_mode, target] :
             {std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh> *>(
                  6946U, 1U, &swarmer_mesh),
              std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh> *>(
                  1978U, 0U, &missile_mesh),
              std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh> *>(8U, 0U,
                                                                                      &homing_mesh),
              std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh> *>(
                  3948U, 1U, &emp_missile_mesh)}) {
            if (fire_sprite_bank_data.size() > offset) {
                const auto decoded = formats::decode_asphalt_duell_mesh_payload(
                    std::span<const std::byte>{fire_sprite_bank_data}.subspan(offset));
                if (const auto *mesh = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
                    mesh && mesh->mode == expected_mode && mesh->vertex_count == 33U &&
                    mesh->face_count == 46U) {
                    ProjectileMesh candidate;
                    bool valid = true;
                    for (std::size_t v = 0; v < mesh->vertex_count; ++v) {
                        const auto source = mesh->vertex(v);
                        if (!source) {
                            valid = false;
                            break;
                        }
                        candidate.vertices.push_back({source->x, source->y, source->z});
                    }
                    for (std::size_t f = 0; valid && f < mesh->face_count; ++f) {
                        const auto source = mesh->face(f);
                        if (!source || source->corner_count < 3U || source->corner_count > 4U ||
                            source->texture_selector < 0x80U) {
                            valid = false;
                            break;
                        }
                        render::OriginalWeaponMeshFace face;
                        face.corner_count = source->corner_count;
                        face.color = source->color_components;
                        for (std::size_t j = 0; j < face.corner_count; ++j) {
                            if (source->vertex_indices[j] < 0 ||
                                static_cast<std::size_t>(source->vertex_indices[j]) >=
                                    candidate.vertices.size()) {
                                valid = false;
                                break;
                            }
                            face.vertices[j] =
                                static_cast<std::uint16_t>(source->vertex_indices[j]);
                        }
                        candidate.faces.push_back(face);
                    }
                    if (valid) *target = std::move(candidate);
                }
            }
        }
        // Original car-local 13-frame plume, identified by the r118 draw trace.
        constexpr std::size_t low_health_bank_offset = 113592U;
        if (fire_sprite_bank_data.size() > low_health_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(low_health_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 13U && bank->frames.size() == 13U &&
                bank->frames[0].width == 22U && bank->frames[0].height == 16U &&
                bank->frames[0].x_offset == -9 && bank->frames[0].y_offset == -8 &&
                bank->frames[10].width == 40U && bank->frames[10].height == 29U)
                low_health_sprite_bank = *bank;
        }
        // DAT 357 BM15 Nitro flame bank: 23 frames, frame 0 76x55 at (-38,-17). Observed
        // in the Nitro capture (analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md).
        constexpr std::size_t nitro_flame_bank_offset = 142829U;
        if (fire_sprite_bank_data.size() > nitro_flame_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(nitro_flame_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 23U && bank->frames.size() == 23U &&
                bank->frames[0].width == 76U && bank->frames[0].height == 55U &&
                bank->frames[0].x_offset == -38 && bank->frames[0].y_offset == -17)
                nitro_flame_sprite_bank = *bank;
        }
        // Original attached Laser vehicle-hit bank, observed in r129.
        constexpr std::size_t laser_impact_bank_offset = 474534U;
        if (fire_sprite_bank_data.size() > laser_impact_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(
                    laser_impact_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 9U && bank->frames.size() == 9U &&
                bank->frames[0].width == 24U && bank->frames[0].height == 17U)
                laser_impact_sprite_bank = *bank;
        }
        // DAT 357 effect 21 is the single-frame subtype-1 Plasma sprite.
        constexpr std::size_t plasma_bank_offset = 52048U;
        if (fire_sprite_bank_data.size() > plasma_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(plasma_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames.size() == 1U &&
                bank->frames[0].width == 50U && bank->frames[0].height == 33U &&
                bank->frames[0].x_offset == -25 && bank->frames[0].y_offset == -9)
                plasma_sprite_bank = *bank;
        }
        // DAT 357 effect 23 is the six-frame Quantumtorpedo sprite.
        constexpr std::size_t quantum_bank_offset = 55695U;
        if (fire_sprite_bank_data.size() > quantum_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(quantum_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 6U && bank->frames.size() == 6U &&
                bank->frames[0].width == 44U && bank->frames[0].height == 44U &&
                bank->frames[0].x_offset == -22 && bank->frames[0].y_offset == -22)
                quantum_sprite_bank = *bank;
        }
        // DAT 357 effect 22 is the single-frame cluster-fragment sprite: weapon 9's
        // descriptor selects scene slot 2 (subtype 1, one frame, divisor 4), and the
        // scene lookup maps effect 22 to slot 2 (type 1) in captured dumps.
        constexpr std::size_t fragment_bank_offset = 55067U;
        if (fire_sprite_bank_data.size() > fragment_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(fragment_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames.size() == 1U &&
                bank->frames[0].width == 8U && bank->frames[0].height == 7U &&
                bank->frames[0].x_offset == -4 && bank->frames[0].y_offset == 0)
                fragment_sprite_bank = *bank;
        }
        // DAT 357 effect entry 111 points to this 23-frame BM15 bank.
        constexpr std::size_t flag_bank_offset = 142829U;
        if (fire_sprite_bank_data.size() > flag_bank_offset) {
            const auto parsed_flag = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(flag_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed_flag);
                bank && bank->frame_count == 23U)
                flag_sprite_bank = *bank;
        }
        // DAT 357 effect entry 121 is the definition-9 repair pickup.
        constexpr std::size_t armor_bank_offset = 703254U;
        if (fire_sprite_bank_data.size() > armor_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(armor_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames[0].width == 28U &&
                bank->frames[0].height == 15U && bank->frames[0].x_offset == -14 &&
                bank->frames[0].y_offset == -10)
                armor_sprite_bank = *bank;
        }
        // FUN_0040f060 maps definition 5's kind-20 row to DAT 357 effect 60.
        // Its 30-frame BM15 bank is the rotating gold dollar pickup.
        constexpr std::size_t attack_bonus_pickup_bank_offset = 103390U;
        if (fire_sprite_bank_data.size() > attack_bonus_pickup_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(
                    attack_bonus_pickup_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 30U && bank->frames.size() == 30U &&
                bank->frames[0].width == 14U && bank->frames[0].height == 18U &&
                bank->frames[0].x_offset == -7 && bank->frames[0].y_offset == -17)
                attack_bonus_pickup_sprite_bank = *bank;
        }
        constexpr std::size_t refill_bank_offset = 704428U;
        if (fire_sprite_bank_data.size() > refill_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(refill_bank_offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames[0].width == 28U &&
                bank->frames[0].height == 15U && bank->frames[0].x_offset == -14 &&
                bank->frames[0].y_offset == -10)
                refill_sprite_bank = *bank;
        }
        // FUN_0040f060 (0x40f44f..0x40f496) rear-object DAT 357 effect banks:
        // 0=mine (40), 1=oil (50), 2=glue (51), 3=emp (41), 4=cluster (42).
        struct RearBankSpec {
            std::size_t offset;
            std::uint16_t frames;
            std::uint16_t width;
            std::uint16_t height;
            std::int16_t x_offset;
            std::int16_t y_offset;
        };
        constexpr std::array<RearBankSpec, 5U> kRearBankSpecs{{
            {73313U, 10U, 24U, 12U, -11, -7},
            {85703U, 10U, 40U, 15U, -15, -6},
            {94356U, 10U, 40U, 15U, -16, -6},
            {79005U, 10U, 24U, 12U, -11, -7},
            {84697U, 1U, 22U, 14U, -11, -2},
        }};
        for (std::size_t i = 0U; i < kRearBankSpecs.size(); ++i) {
            const auto &spec = kRearBankSpecs[i];
            if (fire_sprite_bank_data.size() <= spec.offset) continue;
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(spec.offset));
            if (const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == spec.frames && !bank->frames.empty() &&
                bank->frames[0].width == spec.width && bank->frames[0].height == spec.height &&
                bank->frames[0].x_offset == spec.x_offset &&
                bank->frames[0].y_offset == spec.y_offset) {
                rear_object_sprite_banks[i] = *bank;
            }
        }
        lamp_sprite_bank = formats::find_bm15_lamp_bank(fire_sprite_bank_data);
        if (!fire_sprite_bank) {
            std::cerr << "fire_sprite_bank=unavailable bank_not_found\n";
        }
    } catch (const std::exception &error) {
        std::cerr << "fire_sprite_bank=unavailable " << error.what() << '\n';
    }
    try {
        fun_ammo_banner = formats::decode_hud_sprite(dat.read(234U, 4096U, "Ammo up banner"));
        fun_armor_banner = formats::decode_hud_sprite(dat.read(239U, 4096U, "Armor up banner"));
        fun_attack_bonus_banner =
            formats::decode_hud_sprite(dat.read(236U, 4096U, "Attack bonus banner"));
        fun_combo_x_sprite = formats::decode_hud_sprite(dat.read(224U, 4096U, "Fun combo x glyph"));
    } catch (const std::exception &error) {
        std::cerr << "fun_ammo_banner=unavailable " << error.what() << '\n';
    }
}

} // namespace mcr::app::race

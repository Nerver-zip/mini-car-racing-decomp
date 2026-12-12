#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {

using mcr::formats::Bm15SpriteBank;
using mcr::formats::Bm15SpriteBankError;
using mcr::formats::Bm15SpriteBankErrorCode;
using mcr::formats::find_bm15_fire_bank;
using mcr::formats::parse_bm15_sprite_bank;
using mcr::formats::parse_datfile_index;

constexpr int skip_code = 77;

void write_u16(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint16_t value) {
    bytes[offset] = static_cast<std::byte>(value & 0xffU);
    bytes[offset + 1] = static_cast<std::byte>((value >> 8U) & 0xffU);
}

void write_u32(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i) {
        bytes[offset + i] =
            static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    }
}

std::uint32_t fnv1a(std::span<const std::byte> bytes) {
    std::uint32_t hash = 2166136261U;
    for (const auto byte : bytes) {
        hash ^= std::to_integer<std::uint32_t>(byte);
        hash *= 16777619U;
    }
    return hash;
}

std::vector<std::byte> make_synthetic_bank() {
    std::vector<std::byte> bytes(16U + 4U + 8U + 4U + 2U + 8U + 1U + 1U);
    write_u32(bytes, 0U, 0x35314d42U);
    write_u16(bytes, 4U, 2U);
    write_u16(bytes, 0x0eU, 2U);
    write_u16(bytes, 0x10U, 0x0000U);
    write_u16(bytes, 0x12U, 0x6700U);
    std::size_t offset = 0x14U;
    write_u16(bytes, offset, 2U);
    write_u16(bytes, offset + 2U, 2U);
    write_u16(bytes, offset + 4U, 0xffffU);
    write_u16(bytes, offset + 6U, 0xfffeU);
    offset += 8U;
    bytes[offset + 0U] = std::byte{0};
    bytes[offset + 1U] = std::byte{1};
    bytes[offset + 2U] = std::byte{1};
    bytes[offset + 3U] = std::byte{0};
    offset += 4U;
    bytes[offset + 0U] = std::byte{0x80};
    bytes[offset + 1U] = std::byte{0x00};
    offset += 2U;
    write_u16(bytes, offset, 1U);
    write_u16(bytes, offset + 2U, 1U);
    write_u16(bytes, offset + 4U, 0U);
    write_u16(bytes, offset + 6U, 0U);
    offset += 8U;
    bytes[offset] = std::byte{1};
    offset += 1U;
    bytes[offset] = std::byte{0xf0};
    return bytes;
}

std::vector<std::byte> make_synthetic_spark_bank() {
    constexpr std::array<std::array<std::uint16_t, 2>, 10> sizes{{
        {{12, 9}}, {{14, 13}}, {{20, 18}}, {{26, 23}}, {{32, 27}},
        {{36, 31}}, {{38, 33}}, {{40, 35}}, {{40, 36}}, {{26, 28}},
    }};
    std::vector<std::byte> bytes(16U + 2U);
    write_u32(bytes, 0U, 0x35314d42U);
    write_u16(bytes, 4U, 10U);
    write_u16(bytes, 0x0eU, 1U);
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const auto offset = bytes.size();
        const auto pixels = static_cast<std::size_t>(sizes[i][0]) * sizes[i][1];
        bytes.resize(offset + 8U + pixels + (pixels + 1U) / 2U);
        write_u16(bytes, offset, sizes[i][0]);
        write_u16(bytes, offset + 2U, sizes[i][1]);
        if (i == 0U || i == 1U) {
            write_u16(bytes, offset + 4U, i == 0U ? 0xfffbU : 0xfffaU);
            write_u16(bytes, offset + 6U, i == 0U ? 0xfffcU : 0xfff7U);
        }
    }
    return bytes;
}

bool validate_real_dat(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::array<std::byte, 3400U> index_bytes{};
    file.read(reinterpret_cast<char*>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    const auto file_size = std::filesystem::file_size(path);
    const auto index = parse_datfile_index(index_bytes, file_size);
    const auto* parsed_index = std::get_if<mcr::formats::DatfileIndex>(&index);
    if (parsed_index == nullptr) return false;
    const auto extent = parsed_index->entry(357U);
    if (!extent) return false;
    std::vector<std::byte> resource(extent->length);
    file.clear();
    file.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    file.read(reinterpret_cast<char*>(resource.data()),
              static_cast<std::streamsize>(resource.size()));
    if (file.gcount() != static_cast<std::streamsize>(resource.size())) {
        return false;
    }
    const auto bank = find_bm15_fire_bank(resource);
    if (!bank) {
        std::fprintf(stderr, "bm15: fire bank not found (resource %zu bytes)\n",
                     resource.size());
        return false;
    }
    std::fprintf(stderr,
                 "bm15: fc=%u frames=%zu pal1=%04x f4=%ux%u f7=%ux%u "
                 "color=%08x alpha=%08x\n",
                 bank->frame_count, bank->frames.size(), bank->palette[1U],
                 bank->frames[4U].width, bank->frames[4U].height,
                 bank->frames[7U].width, bank->frames[7U].height,
                 fnv1a(bank->frames[4U].color_indices),
                 fnv1a(bank->frames[4U].alpha_nibbles));
    bool ok = bank->frame_count == 25U && bank->frames.size() == 25U;
    ok &= bank->palette.size() == 256U && bank->palette[1U] == 0x8c00U;
    ok &= bank->frames[4U].width == 74U && bank->frames[4U].height == 81U;
    ok &= bank->frames[7U].width == 96U && bank->frames[7U].height == 96U;
    ok &= fnv1a(bank->frames[4U].color_indices) == 0x3f9694e1U;
    ok &= fnv1a(bank->frames[4U].alpha_nibbles) == 0x6ca2768dU;
    const auto spark = mcr::formats::find_bm15_spark_bank(resource);
    ok &= spark && spark->frames.size() == 10U &&
          spark->frames[0].width == 12U && spark->frames[0].height == 9U &&
          spark->frames[1].x_offset == -6 && spark->frames[1].y_offset == -9;

    // Effect 21 is the single-frame projectile sprite selected for Plasma.
    constexpr std::size_t plasma_offset = 52048U;
    if (resource.size() <= plasma_offset) return false;
    const auto plasma_result = parse_bm15_sprite_bank(
        std::span<const std::byte>{resource}.subspan(plasma_offset));
    const auto* plasma = std::get_if<Bm15SpriteBank>(&plasma_result);
    ok &= plasma && plasma->frame_count == 1U && plasma->frames.size() == 1U &&
          plasma->frames[0].width == 50U && plasma->frames[0].height == 33U &&
          plasma->frames[0].x_offset == -25 && plasma->frames[0].y_offset == -9;
    constexpr std::size_t quantum_offset = 55695U;
    if (resource.size() <= quantum_offset) return false;
    const auto quantum_result = parse_bm15_sprite_bank(
        std::span<const std::byte>{resource}.subspan(quantum_offset));
    const auto* quantum = std::get_if<Bm15SpriteBank>(&quantum_result);
    ok &= quantum && quantum->frame_count == 6U && quantum->frames.size() == 6U &&
          quantum->frames[0].width == 44U && quantum->frames[0].height == 44U &&
          quantum->frames[0].x_offset == -22 && quantum->frames[0].y_offset == -22;

    // Effect 22 is the single-frame cluster-fragment sprite (weapon 9, scene slot 2).
    constexpr std::size_t fragment_offset = 55067U;
    if (resource.size() <= fragment_offset) return false;
    const auto fragment_result = parse_bm15_sprite_bank(
        std::span<const std::byte>{resource}.subspan(fragment_offset));
    const auto* fragment = std::get_if<Bm15SpriteBank>(&fragment_result);
    ok &= fragment && fragment->frame_count == 1U && fragment->frames.size() == 1U &&
          fragment->frames[0].width == 8U && fragment->frames[0].height == 7U &&
          fragment->frames[0].x_offset == -4 && fragment->frames[0].y_offset == 0;

    // The 26 type-1 effects (20, 21, 22, 23, 40, 41, 42, 50, 51, 60, 100, 110-123, 160)
    // take scene slots 0-25 in ascending effect order; slot k is the k-th BM15 bank in
    // resource order. Offsets and frame counts were scanned from the canonical DAT.
    constexpr std::array<std::pair<std::size_t, std::uint16_t>, 26U> kSlotBanks{{
        {9944U, 30U},    {52048U, 1U},    {55067U, 1U},    {55695U, 6U},    {73313U, 10U},
        {79005U, 10U},   {84697U, 1U},    {85703U, 10U},   {94356U, 10U},   {103390U, 30U},
        {113592U, 13U},  {130138U, 10U},  {142829U, 23U},  {178661U, 19U},  {222645U, 22U},
        {459151U, 9U},   {474534U, 9U},   {489458U, 10U},  {501246U, 30U},  {565031U, 9U},
        {575374U, 29U},  {650329U, 30U},  {703254U, 1U},   {704428U, 1U},   {705602U, 25U},
        {1124481U, 2U}}};
    for (const auto& [offset, frames] : kSlotBanks) {
        if (resource.size() <= offset) return false;
        const auto slot_result = parse_bm15_sprite_bank(
            std::span<const std::byte>{resource}.subspan(offset));
        const auto* slot_bank = std::get_if<Bm15SpriteBank>(&slot_result);
        ok &= slot_bank && slot_bank->frame_count == frames;
    }

    // FUN_0040f060's definition-5 row is kind 20 and maps to effect 60.
    constexpr std::size_t attack_bonus_offset = 103390U;
    if (resource.size() <= attack_bonus_offset) return false;
    const auto attack_bonus_result = parse_bm15_sprite_bank(
        std::span<const std::byte>{resource}.subspan(attack_bonus_offset));
    const auto* attack_bonus = std::get_if<Bm15SpriteBank>(&attack_bonus_result);
    ok &= attack_bonus && attack_bonus->frame_count == 30U &&
          attack_bonus->frames.size() == 30U &&
          attack_bonus->frames[0].width == 14U &&
          attack_bonus->frames[0].height == 18U &&
          attack_bonus->frames[0].x_offset == -7 &&
          attack_bonus->frames[0].y_offset == -17;

    // Rear-object DAT 357 BM15 banks (FUN_0040f060: mine, oil, glue, emp, cluster).
    struct RearBankExpect {
        std::size_t offset;
        std::uint16_t frames;
        std::uint16_t width;
        std::uint16_t height;
        std::int16_t x_offset;
        std::int16_t y_offset;
    };
    constexpr std::array<RearBankExpect, 5U> kRearBanks{{
        {73313U, 10U, 24U, 12U, -11, -7},
        {85703U, 10U, 40U, 15U, -15, -6},
        {94356U, 10U, 40U, 15U, -16, -6},
        {79005U, 10U, 24U, 12U, -11, -7},
        {84697U, 1U, 22U, 14U, -11, -2},
    }};
    for (const auto& exp : kRearBanks) {
        if (resource.size() <= exp.offset) return false;
        const auto parsed = parse_bm15_sprite_bank(
            std::span<const std::byte>{resource}.subspan(exp.offset));
        const auto* rear = std::get_if<Bm15SpriteBank>(&parsed);
        ok &= rear != nullptr && rear->frame_count == exp.frames &&
              rear->frames.size() == exp.frames &&
              rear->frames[0].width == exp.width &&
              rear->frames[0].height == exp.height &&
              rear->frames[0].x_offset == exp.x_offset &&
              rear->frames[0].y_offset == exp.y_offset;
    }
    return ok;
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        if (!std::filesystem::exists(argv[1])) return skip_code;
        if (!validate_real_dat(argv[1])) return 1;
    }

    bool ok = true;
    const auto bytes = make_synthetic_bank();
    ok &= !mcr::formats::find_bm15_spark_bank(bytes);
    const auto synthetic_spark = make_synthetic_spark_bank();
    const auto found_spark = mcr::formats::find_bm15_spark_bank(synthetic_spark);
    ok &= found_spark && found_spark->frames.size() == 10U;
    const auto parsed = parse_bm15_sprite_bank(bytes);
    const auto* bank = std::get_if<Bm15SpriteBank>(&parsed);
    ok &= bank != nullptr;
    if (bank == nullptr) return 1;
    ok &= bank->frame_count == 2U && bank->frames.size() == 2U;
    ok &= bank->palette.size() == 2U;
    ok &= bank->palette[0U] == 0x0000U;
    ok &= bank->palette[1U] == 0xce00U;
    ok &= bank->frames[0U].width == 2U && bank->frames[0U].height == 2U;
    ok &= bank->frames[0U].x_offset == -1 && bank->frames[0U].y_offset == -2;
    ok &= bank->frames[0U].color_indices.size() == 4U;
    ok &= bank->frames[0U].alpha_nibbles.size() == 2U;
    ok &= std::to_integer<int>(bank->frames[0U].alpha_nibbles[0U]) == 0x80;
    ok &= bank->frames[1U].color_indices.size() == 1U;
    ok &= bank->frames[1U].alpha_nibbles.size() == 1U;

    auto bad_magic = bytes;
    bad_magic[0] = std::byte{'X'};
    const auto bad = parse_bm15_sprite_bank(bad_magic);
    const auto* bad_error = std::get_if<Bm15SpriteBankError>(&bad);
    ok &= bad_error != nullptr &&
          bad_error->code == Bm15SpriteBankErrorCode::bad_magic;

    auto truncated = bytes;
    truncated.resize(truncated.size() - 1U);
    const auto short_result = parse_bm15_sprite_bank(truncated);
    const auto* short_error =
        std::get_if<Bm15SpriteBankError>(&short_result);
    ok &= short_error != nullptr &&
          short_error->code == Bm15SpriteBankErrorCode::invalid_frame;

    return ok ? 0 : 1;
}

// Nitro flame draw check: composites the DAT 357 BM15 flame frame (resource 357 at offset 142829)
// onto each captured pre-blit RGB565 raster (FUN_NITRO_PIXELS, fun_nitro_pixels.bin) at the blit
// origin and frame, and compares with the captured post-blit raster. Driven by nitro_flame_verify.py.
// Scratch: composite the native DAT 357 flame frame onto each captured pre-blit raster and
// compare with the captured post-blit raster (RGB565). No visibility cover.
#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include <array>
#include <filesystem>
#include "mcr/formats/datfile_index.hpp"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <span>
#include <variant>
#include <vector>

int main(int argc, char** argv) {
    std::ifstream dat(argv[1], std::ios::binary);
    const auto file_size = std::filesystem::file_size(argv[1]);
    std::array<std::byte, mcr::formats::datfile_index_size> table{};
    dat.read(reinterpret_cast<char*>(table.data()), static_cast<std::streamsize>(table.size()));
    const auto parsed_index = mcr::formats::parse_datfile_index(table, file_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed_index);
    if (!index) { std::puts("index parse failed"); return 2; }
    const auto extent = index->entry(357U);
    if (!extent) { std::puts("no resource 357"); return 2; }
    std::vector<std::byte> dat_bytes(extent->length);
    dat.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    dat.read(reinterpret_cast<char*>(dat_bytes.data()), static_cast<std::streamsize>(dat_bytes.size()));
    const std::size_t bank_offset = 142829U;
    auto parsed = mcr::formats::parse_bm15_sprite_bank(std::span<const std::byte>{dat_bytes}.subspan(bank_offset));
    auto* bank = std::get_if<mcr::formats::Bm15SpriteBank>(&parsed);
    if (!bank) { std::puts("bank parse failed"); return 2; }
    std::printf("bank frames %zu palette %zu frame0 %ux%u off %d,%d\n", bank->frames.size(), bank->palette.size(),
                bank->frames[0].width, bank->frames[0].height, bank->frames[0].x_offset, bank->frames[0].y_offset);

    std::ifstream in(argv[2], std::ios::binary);
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)), {});
    const std::size_t raster_bytes = 640U * 220U * 2U;
    const std::size_t step = 16U + 0x80U + 2U * raster_bytes;
    const std::size_t blits = data.size() / step;
    std::size_t total_rect = 0, total_outside = 0, total_orig_changed = 0, total_native_changed = 0, blits_bad = 0;
    for (std::size_t b = 0; b < blits; ++b) {
        const unsigned char* base = &data[b * step];
        std::uint32_t tick; std::memcpy(&tick, base, 4);
        const unsigned char* obj = base + 16;
        std::int32_t ox, oy; std::memcpy(&ox, obj + 0x50, 4); std::memcpy(&oy, obj + 0x54, 4);
        const unsigned frame = obj[0x68];
        std::vector<std::uint16_t> pre(640U * 220U), post(640U * 220U);
        std::memcpy(pre.data(), base + 16 + 0x80, raster_bytes);
        std::memcpy(post.data(), base + 16 + 0x80 + raster_bytes, raster_bytes);
        if (frame >= bank->frames.size()) { std::printf("blit %zu frame %u out of range\n", b, frame); continue; }
        const auto& fr = bank->frames[frame];
        std::vector<std::uint16_t> native = pre;
        const bool ok = mcr::render::composite_original_weapon_sprite(
            std::span<std::uint16_t>{native}, 640, 220, fr, std::span<const std::uint16_t>{bank->palette}, ox, oy, 0, nullptr);
        std::size_t rect_mis = 0, outside_mis = 0, orig_changed = 0, native_changed = 0;
        for (int y = 0; y < 220; ++y) for (int x = 0; x < 640; ++x) {
            const std::size_t i = std::size_t(y) * 640 + x;
            const bool in_rect = x >= ox && x < ox + int(fr.width) && y >= oy && y < oy + int(fr.height);
            if (pre[i] != post[i]) ++orig_changed;
            if (native[i] != pre[i]) ++native_changed;
            if (native[i] != post[i]) { if (in_rect) ++rect_mis; else ++outside_mis; }
        }
        total_rect += rect_mis; total_outside += outside_mis; total_orig_changed += orig_changed; total_native_changed += native_changed;
        if (rect_mis || outside_mis) ++blits_bad;
        std::printf("blit %zu tick %u origin %d,%d frame %u ok=%d orig_changed %zu native_changed %zu rect_mismatch %zu outside_mismatch %zu\n",
                    b, tick, ox, oy, frame, ok ? 1 : 0, orig_changed, native_changed, rect_mis, outside_mis);
    }
    std::printf("SUMMARY blits %zu blits_with_mismatch %zu rect_mismatch %zu outside_mismatch %zu orig_changed %zu native_changed %zu\n",
                blits, blits_bad, total_rect, total_outside, total_orig_changed, total_native_changed);
    return 0;
}
